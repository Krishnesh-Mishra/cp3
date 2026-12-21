// =============================================================================
// src/std/json/parse.cpp - the `std/json` parse engine translation unit.
//
// OWNERSHIP: the std/json family (src/std/json/**). The engine back-end for
// the `std/json` reader (cp3/std/json_parse.hpp): the vendored simdjson DOM
// parser (vendor/third_party/simdjson, v5.1.1, Apache-2.0). This is the ONLY
// translation unit that includes simdjson.h - generated code keeps including
// cp3/std/json_parse.hpp only, so the amalgamation never enters a consumer
// module and is compiled exactly once per program (the std/json native row,
// src/std/json/native.hpp, owns both this TU and vendor/third_party/simdjson/
// src/simdjson.cpp; the row marker selects them only for programs whose text
// names the `std/json` parse/verify spellings).
//
// Contract with cp3/std/json_parse.hpp:
//   * success -> the same Value tree the recursive-descent reader builds;
//     all numbers carry their exact double (int64/uint64/double tape tags all
//     convert through round-to-nearest-even, the same conversion fast_float
//     performs over the raw token; `-0` rides DOUBLE because this TU is
//     compiled with -DSIMDJSON_MINUS_ZERO_AS_FLOAT=1).
//   * failure -> std::nullopt. Every engine failure mode is mapped onto the
//     hand-written reader instead of onto new diagnostics: malformed input,
//     a duplicate key and engine conditions this code cannot reproduce
//     exactly all re-run the recursive-descent reader, which throws the
//     canonical ParseError (same message, same byte offset). Engine errors
//     never reach callers.
//
// The duplicate-key rule (STDLIB spec: never first/last-writer-wins) is not
// detectable by the engine, so the walker below checks it per object while
// building the tree.
// =============================================================================

#include "cp3/std/json_parse.hpp"

#include <cstddef>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "simdjson.h"

namespace cp3::runtime::json::parse_detail {

namespace {

// Internal to this TU: the engine reached a shape it cannot reproduce
// exactly (a duplicate key, a BIGINT - number_as_string is never enabled - or
// anything unexpected). The caller maps it onto the hand-written reader.
class EngineUnsupported {};

// One reusable DOM parser per thread: its tape/string buffers amortize across
// calls, and no state is shared across threads. The engine is eager
// (structural scan + tape build + validation happen inside parse()), so an
// accepted document is fully valid UTF-8 with a fully consumed root and no
// trailing content (anything else is an engine error, mapped onto the
// hand-written reader).
thread_local simdjson::dom::parser gParser;

Value valueFromDom(const simdjson::dom::element& element) {
    switch (element.type()) {
        case simdjson::dom::element_type::ARRAY: {
            Value out;
            out.kind = Value::Kind::Array;
            const simdjson::dom::array array = element.get_array();
            // The engine already knows the element count; reserving once is
            // the difference between one allocation and a geometric regrowth
            // of the whole subtree (a 50,000 element array copies ~10 MB of
            // fat nodes otherwise, then frees them again).
            out.items.reserve(array.size());
            for (const simdjson::dom::element item : array) {
                out.items.push_back(valueFromDom(item));
            }
            return out;
        }
        case simdjson::dom::element_type::OBJECT: {
            Value out;
            out.kind = Value::Kind::Object;
            const simdjson::dom::object object = element.get_object();
            out.fields.reserve(object.size());
            for (const simdjson::dom::key_value_pair field : object) {
                std::string key(field.key);
                // A duplicate key throws (never first/last-writer-wins). The
                // engine does not detect duplicates, so the walker does it
                // during the build; the caller re-runs the hand-written
                // reader to produce the canonical diagnostic + byte offset.
                for (const Value::Field& entry : out.fields) {
                    if (entry.key == key) {
                        throw EngineUnsupported{};
                    }
                }
                out.fields.emplace_back(std::move(key),
                                        valueFromDom(field.value));
            }
            return out;
        }
        case simdjson::dom::element_type::STRING: {
            const std::string_view text = element.get_string();
            Value out;
            out.kind = Value::Kind::String;
            out.text = std::string(text);
            return out;
        }
        case simdjson::dom::element_type::INT64:
        case simdjson::dom::element_type::UINT64:
        case simdjson::dom::element_type::DOUBLE: {
            // The tape tag only records how the number was written; all three
            // carry the exact value. int64/uint64 -> double is correctly
            // rounded, the same conversion fast_float performs over the raw
            // token, and overflows to infinity were rejected by the engine
            // (the hand-written reader accepts them, so they take the
            // fallback). `-0` is stored as DOUBLE(-0.0) under
            // SIMDJSON_MINUS_ZERO_AS_FLOAT=1, so the sign survives too.
            const double number = element.get_double();
            Value out;
            out.kind = Value::Kind::Number;
            out.number = number;
            // v0.3.0 §3.7: keep the exact integer text for INT64/UINT64 (an
            // integer-typed slot converts from it without a double detour).
            // A DOUBLE element has no raw token here; its exact text comes
            // from the hand-written reader instead.
            if (element.type() == simdjson::dom::element_type::INT64) {
                out.text = std::to_string(element.get_int64());
            } else if (element.type() == simdjson::dom::element_type::UINT64) {
                out.text = std::to_string(element.get_uint64());
            }
            return out;
        }
        case simdjson::dom::element_type::BOOL: {
            const bool boolean = element.get_bool();
            Value out;
            out.kind = Value::Kind::Bool;
            out.boolean = boolean;
            return out;
        }
        case simdjson::dom::element_type::NULL_VALUE:
            return nullValue();
        default:
            // BIGINT (number_as_string is never enabled, so unreachable) and
            // anything else unexpected: the hand-written reader handles it.
            throw EngineUnsupported{};
    }
}

}  // namespace

// =============================================================================
// The typed record fast path (the `Record` view of cp3/std/json_parse.hpp)
// =============================================================================

// One object inside the engine's DOM, plus the values the optional-field
// probe (`findField`) materialises on demand. The cache is a deque so a
// returned `const Value*` stays put while the builder keeps reading.
struct DomObject {
    simdjson::dom::object object;
    mutable std::deque<Value> cache;
    // Sequential-scan cursor for `findElement`: the tape position just past
    // the field the previous lookup found. An iterator is only a tape_ref
    // (document pointer + tape index), so it dies with the document exactly
    // like `object` itself - at the next parse on this thread.
    mutable simdjson::dom::object::iterator cursor;
    mutable bool cursorValid = false;
};

namespace {

// Every view handed out by an earlier parse dies at the next one: nothing
// outside a single `parseRecord` builder call may hold one (the contract in
// cp3/std/json_parse.hpp: a view "lives until the next `parseJsonObject` on
// the same thread" and "stays valid for the builder call that receives it").
// So the slots are pooled instead of freed per parse: `adopt` hands out the
// next slot monotonically within a parse (simultaneously live parents and
// nested objects therefore never alias), `parseJsonObject` resets the count
// to zero, and a reused slot's cache is cleared in `adopt` before anything
// can read it. The pool only grows, to the high-water mark of simultaneous
// `adopt` calls in one parse - the same peak the old per-parse
// `gObjects.clear()` allocation reached, minus the free/realloc per parse.
thread_local std::vector<std::unique_ptr<DomObject>> gObjectPool;
thread_local std::size_t gObjectPoolUsed = 0;

std::optional<simdjson::dom::element> findElement(const DomObject& object,
                                                  const char* name) {
    const std::string_view wanted(name);
    const simdjson::dom::object::iterator end = object.object.end();
    if (!object.cursorValid) {
        object.cursor = object.object.begin();
        object.cursorValid = true;
    }
    // Segment [cursor, end): in-order lookups - the generated builders read
    // fields in declaration order, usually the document order too - hit here
    // without re-comparing the prefix already passed. Keys are unique in
    // every adopted object (`validateDocument` rejected duplicates before
    // adoption), so the first hit in either segment is the only match:
    // exactly the element a from-begin scan returns.
    for (simdjson::dom::object::iterator it = object.cursor; it != end; ++it) {
        if (it.key_equals(wanted)) {
            const simdjson::dom::element value = it.value();
            ++it;
            object.cursor = it;  // park past the match
            return value;
        }
    }
    // Segment [begin, cursor): disjoint from the segment above, so together
    // they compare each field at most once - an out-of-order lookup costs no
    // more than today's from-begin scan, never a second pass over any field.
    const simdjson::dom::object::iterator stop = object.cursor;
    for (simdjson::dom::object::iterator it = object.object.begin();
         it != stop; ++it) {
        if (it.key_equals(wanted)) {
            const simdjson::dom::element value = it.value();
            ++it;
            object.cursor = it;  // park past the match
            return value;
        }
    }
    // Absent: park at begin so the next lookup is the from-begin scan.
    object.cursor = object.object.begin();
    return std::nullopt;
}

[[noreturn]] void missingField(const char* name) {
    throw ParseError(std::string("missing field '") + name + "'");
}

// The same walk `valueFromDom` performs, without building anything: every
// object is checked for duplicate keys (in document order, so the hand-written
// reader throws the same key at the same offset) and every value for a shape
// the engine cannot reproduce exactly. Walking the whole document is required
// for behaviour parity: a duplicate key anywhere is a ParseError today, even
// in a field the builder never reads.
void validateDocument(const simdjson::dom::element& element) {
    using simdjson::dom::element_type;
    switch (element.type()) {
        case element_type::ARRAY: {
            const simdjson::dom::array array = element.get_array();
            for (const simdjson::dom::element item : array) {
                const element_type type = item.type();
                if (type == element_type::ARRAY ||
                    type == element_type::OBJECT) {
                    validateDocument(item);
                } else if (type == element_type::BIGINT) {
                    throw EngineUnsupported{};
                }
            }
            return;
        }
        case element_type::OBJECT: {
            const simdjson::dom::object object = element.get_object();
            // Keys seen so far, in document order: a stack array for the
            // common small object, one heap array above that. The scan and
            // the interleaved recursion are unchanged, so the first duplicate
            // throws at exactly the same field (and the caller re-runs the
            // hand-written reader for the canonical message + offset).
            std::string_view stackSeen[16];
            std::vector<std::string_view> heapSeen;
            std::string_view* seen = stackSeen;
            std::size_t seenCapacity = 16;
            if (object.size() > 16) {
                heapSeen.resize(object.size());
                seen = heapSeen.data();
                seenCapacity = heapSeen.size();
            }
            std::size_t seenCount = 0;
            for (const simdjson::dom::key_value_pair field : object) {
                for (std::size_t i = 0; i < seenCount; ++i) {
                    if (seen[i] == field.key) throw EngineUnsupported{};
                }
                if (seenCount == seenCapacity) {
                    // `object.size()` is saturated, so an array sized by it
                    // can in principle come up short: grow (preserving the
                    // views already recorded) instead of writing past it.
                    const bool fromStack = seen == stackSeen;
                    heapSeen.resize(seenCapacity * 2);
                    if (fromStack) {
                        for (std::size_t i = 0; i < seenCount; ++i) {
                            heapSeen[i] = stackSeen[i];
                        }
                    }
                    seen = heapSeen.data();
                    seenCapacity = heapSeen.size();
                }
                seen[seenCount++] = field.key;
                validateDocument(field.value);
            }
            return;
        }
        case element_type::BIGINT:
            throw EngineUnsupported{};
        default:
            return;
    }
}

// Keep one object view alive for the builder call that is about to run.
// Takes the next pool slot of the current parse: a slot reused from an
// earlier parse has its materialised-value cache cleared here and its scan
// cursor re-parked at the new object's first field, before the new view is
// handed out, so nothing from the dead parse can leak through.
const DomObject* adopt(const simdjson::dom::element& element) {
    if (gObjectPoolUsed == gObjectPool.size()) {
        gObjectPool.push_back(std::make_unique<DomObject>());
    }
    DomObject* node = gObjectPool[gObjectPoolUsed++].get();
    node->cache.clear();
    node->object = element.get_object();
    node->cursor = node->object.begin();
    node->cursorValid = true;
    return node;
}

}  // namespace

std::optional<Value> parseJsonDocument(const std::string& text) {
    try {
        const simdjson::dom::element root = gParser.parse(text);
        return valueFromDom(root);
    } catch (const simdjson::simdjson_error&) {
        // The engine rejected the document (unescaped control characters,
        // invalid UTF-8, unterminated structures, number overflow, trailing
        // content, nesting past the engine's 1024-deep limit, empty input,
        // ...). The hand-written reader re-derives the same Value or the
        // canonical ParseError - never this error code.
        return std::nullopt;
    } catch (const EngineUnsupported&) {
        // A duplicate key (or an unreachable BIGINT). The hand-written
        // reader re-throws the canonical "duplicate key '<key>'" diagnostic
        // with the same byte offset as always.
        return std::nullopt;
    }
}

std::optional<const DomObject*> parseJsonObject(const std::string& text) {
    // Every view from an earlier parse is dead from here on; its slot may be
    // reused by the `adopt` calls of this parse (cache cleared there).
    gObjectPoolUsed = 0;
    try {
        const simdjson::dom::element root = gParser.parse(text);
        if (root.type() != simdjson::dom::element_type::OBJECT) {
            // A valid non-object document: the hand-written reader produces
            // the canonical "expected an object" diagnostic.
            return std::nullopt;
        }
        validateDocument(root);
        return adopt(root);
    } catch (const simdjson::simdjson_error&) {
        return std::nullopt;  // malformed text or an engine limit
    } catch (const EngineUnsupported&) {
        return std::nullopt;  // duplicate key / BIGINT -> canonical offset
    }
}

// The pre-validated sibling of `parseJsonObject` (see cp3/std/
// json_parse.hpp): identical except the `validateDocument` walk is skipped.
// Sound only for stream-delivered slices, whose duplicate keys and structure
// the scanner already rejected/validated. No magnitude scan is kept: with
// `number_as_string` never enabled, simdjson reports an over-64-bit integer
// as BIGINT_ERROR and a float overflow as NUMBER_ERROR from `parse` itself
// (a BIGINT tape element is only ever written under that flag), so oversized
// numbers already return std::nullopt here and take the caller's identical
// hand-written-reader fallback - the guard `validateDocument` performs for
// BIGINT is unreachable on any DOM this parser produces.
std::optional<const DomObject*> parseJsonObjectPrevalidated(const std::string& text) {
    // Every view from an earlier parse is dead from here on (see above).
    gObjectPoolUsed = 0;
    try {
        const simdjson::dom::element root = gParser.parse(text);
        if (root.type() != simdjson::dom::element_type::OBJECT) {
            return std::nullopt;
        }
        return adopt(root);
    } catch (const simdjson::simdjson_error&) {
        return std::nullopt;  // malformed text, number overflow, engine limit
    }
}

double domNumber(const DomObject& object, const char* name) {
    using simdjson::dom::element_type;
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    switch (found->type()) {
        case element_type::INT64:
        case element_type::UINT64:
        case element_type::DOUBLE:
            // The tape tag only records how the number was written; all three
            // carry the exact value (see valueFromDom).
            return found->get_double();
        default:
            throw ParseError("expected a number");
    }
}

// v0.3.0 §3.7: the exact integer value of a number field for integer-typed
// slots, taken straight off the tape. INT64/UINT64 elements return their
// exact value tagged by tape type; a DOUBLE element (a fraction/exponent
// form, or an integer beyond 64-bit) has no raw token here, so
// NeedsExactText makes the record parse re-run the hand-written reader,
// which keeps the source text. The array form collects every element first
// (throwing NeedsExactText / "expected a number" at the first offending
// element, in order) before the caller converts any of them, exactly as the
// old text-vector form did.
DomInteger domInteger(const DomObject& object, const char* name) {
    using simdjson::dom::element_type;
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    switch (found->type()) {
        case element_type::INT64:
            return DomInteger{false, found->get_int64(), 0};
        case element_type::UINT64:
            return DomInteger{true, 0, found->get_uint64()};
        case element_type::DOUBLE:
            throw NeedsExactText{};
        default:
            throw ParseError("expected a number");
    }
}

template <bool DirectI64>
auto collectDomIntegers(const DomObject& object, const char* name) {
    using simdjson::dom::element_type;
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != element_type::ARRAY) {
        throw ParseError("expected an array");
    }
    const simdjson::dom::array array = found->get_array();
    using Output = std::conditional_t<DirectI64, Array<std::int64_t>,
                                      std::vector<DomInteger>>;
    Output out;
    if constexpr (DirectI64) {
        out = makeArray<std::int64_t>();
        out->reserve(array.size());
    } else {
        out.reserve(array.size());
    }
    // Defer range errors until every element has passed the type scan.
    // A later non-number or exact-text fallback has priority.
    std::uint64_t overflow = 0;
    for (const simdjson::dom::element item : array) {
        switch (item.type()) {
            case element_type::INT64:
                if constexpr (DirectI64) out->push_back(item.get_int64());
                else out.push_back(DomInteger{false, item.get_int64(), 0});
                break;
            case element_type::UINT64: {
                const std::uint64_t value = item.get_uint64();
                if constexpr (DirectI64) {
                    if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
                        overflow = value;
                    else
                        out->push_back(static_cast<std::int64_t>(value));
                } else {
                    out.push_back(DomInteger{true, 0, value});
                }
                break;
            }
            case element_type::DOUBLE:
                throw NeedsExactText{};
            default:
                throw ParseError("expected a number");
        }
    }
    if constexpr (DirectI64) {
        if (overflow) {
            (void)jsonIntegerFromDom<std::int64_t>(DomInteger{true, 0, overflow}, name);
        }
    }
    return out;
}

Array<std::int64_t> domI64Array(const DomObject& object, const char* name) {
    return collectDomIntegers<true>(object, name);
}

std::vector<DomInteger> domIntegerArray(const DomObject& object,
                                        const char* name) {
    return collectDomIntegers<false>(object, name);
}

// The text forms, kept for any caller still spelling them: same scans and
// errors as above, rendering the exact value to text only at the end.
std::string domNumberText(const DomObject& object, const char* name) {
    const DomInteger value = domInteger(object, name);
    return value.isUint64 ? std::to_string(value.uint64)
                          : std::to_string(value.int64);
}

std::vector<std::string> domNumberTextArray(const DomObject& object,
                                            const char* name) {
    const std::vector<DomInteger> values = domIntegerArray(object, name);
    std::vector<std::string> out;
    out.reserve(values.size());
    for (const DomInteger& value : values) {
        out.push_back(value.isUint64 ? std::to_string(value.uint64)
                                     : std::to_string(value.int64));
    }
    return out;
}

std::string domString(const DomObject& object, const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != simdjson::dom::element_type::STRING) {
        throw ParseError("expected a string");
    }
    const std::string_view text = found->get_string();
    return std::string(text);
}

bool domBool(const DomObject& object, const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != simdjson::dom::element_type::BOOL) {
        throw ParseError("expected a boolean");
    }
    return found->get_bool();
}

std::vector<double> domNumberArray(const DomObject& object, const char* name) {
    using simdjson::dom::element_type;
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != element_type::ARRAY) {
        throw ParseError("expected an array");
    }
    const simdjson::dom::array array = found->get_array();
    std::vector<double> out;
    out.reserve(array.size());
    for (const simdjson::dom::element item : array) {
        const element_type type = item.type();
        if (type != element_type::INT64 && type != element_type::UINT64 &&
            type != element_type::DOUBLE) {
            throw ParseError("expected a number");
        }
        out.push_back(item.get_double());
    }
    return out;
}

std::vector<std::string> domStringArray(const DomObject& object,
                                        const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != simdjson::dom::element_type::ARRAY) {
        throw ParseError("expected an array");
    }
    const simdjson::dom::array array = found->get_array();
    std::vector<std::string> out;
    out.reserve(array.size());
    for (const simdjson::dom::element item : array) {
        if (item.type() != simdjson::dom::element_type::STRING) {
            throw ParseError("expected a string");
        }
        const std::string_view text = item.get_string();
        out.emplace_back(text);
    }
    return out;
}

std::vector<bool> domBoolArray(const DomObject& object, const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != simdjson::dom::element_type::ARRAY) {
        throw ParseError("expected an array");
    }
    const simdjson::dom::array array = found->get_array();
    std::vector<bool> out;
    out.reserve(array.size());
    for (const simdjson::dom::element item : array) {
        if (item.type() != simdjson::dom::element_type::BOOL) {
            throw ParseError("expected a boolean");
        }
        out.push_back(item.get_bool());
    }
    return out;
}

const DomObject* domRecord(const DomObject& object, const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) missingField(name);
    if (found->type() != simdjson::dom::element_type::OBJECT) {
        throw ParseError("expected an object");
    }
    return adopt(*found);
}

const Value& domRequire(const DomObject& object, const char* name) {
    const Value* found = domFind(object, name);
    if (found == nullptr) missingField(name);
    return *found;
}

const Value* domFind(const DomObject& object, const char* name) {
    const std::optional<simdjson::dom::element> found =
        findElement(object, name);
    if (!found) return nullptr;
    object.cache.emplace_back(valueFromDom(*found));
    return &object.cache.back();
}

}  // namespace cp3::runtime::json::parse_detail
