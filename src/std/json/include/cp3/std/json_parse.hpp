// =============================================================================
// cp3/std/json_parse.hpp - the `std/json` reader (parse) side.
//
// OWNERSHIP: the std/json family (src/std/json/**). Additive to the
// generated-code ABI (D14): all functions are `inline`, header-only. Included
// by cp3/std/json.hpp, which owns the codegen contract comment.
//
// The JSON parse is two layers:
//   * the conversion front-end (this header) - the typed surface codegen
//     spells, unchanged;
//   * the engine back-end - the vendored simdjson DOM parser, reached through
//     `parse_detail::parseJsonDocument` (src/std/json/parse.cpp, the single
//     engine TU - simdjson.h is deliberately not included here). The engine
//     decides the bytes of each scalar and validates the structure; this
//     header decides the cursor. Any engine failure (invalid document, a
//     duplicate key, a shape the engine cannot reproduce exactly) re-runs the
//     recursive-descent reader below, which throws the canonical ParseError
//     (same message, same byte offset) - malformed input behaves exactly as
//     it always has; valid input never touches it.
//   * the recursive-descent reader - kept verbatim as the malformed-input
//     diagnostic engine and as the fallback for values the engine cannot
//     reproduce bit-exactly (duplicate keys are detected by the engine
//     walker and re-thrown here for the canonical offset).
//
// The recursive-descent JSON reader plus the typed surface codegen spells:
//   * `parseNumber` / `parseString` / `parseBoolean` for a primitive `T`,
//   * `parseArray<T>` for `T[]` (the element conversion via `convertElement`),
//   * `parseRecord(text, builder)` for a record shape: the generated builder
//     reads every declared field through `numberField`/`stringField`/... and
//     throws `ParseError` on a missing or mistyped one,
//   * `recordField(fields, name, build)` for a nested record field: the same
//     contract one level down;
//   * `recordValue(v, build)` / `findField(fields, name)` for a nested record
//     value the builder already holds (a present optional field) and for a
//     non-throwing presence probe, respectively;
//   * `verifyRecord` and the primitive `verify*` readers for `JSON.verify<T>`:
//     the same checker, folded into `bool` — `false` on any failure, never a
//     throw;
//   * A duplicate key in an object throws `ParseError` (never first/last-
//     writer-wins); keys are matched case-sensitively.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <limits>
#include <type_traits>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <fast_float/fast_float.h>

#include "cp3/core/runtime.hpp"  // SyntaxError / RangeError (v0.3.0 §3.7)
#include "cp3/std/json_value.hpp"

namespace cp3::runtime::json {

namespace parse_detail {

// Implemented in src/std/json/parse.cpp - the simdjson engine TU. Kept out of
// every generated module on purpose: simdjson.h is a multi-thousand-line
// amalgamation, and generated code never needs it directly. Returns the
// parsed document, or std::nullopt on any engine failure (invalid document,
// a duplicate key, an engine condition this code cannot reproduce exactly);
// the caller then re-runs the hand-written reader for the canonical
// diagnostic.
std::optional<Value> parseJsonDocument(const std::string& text);

// One JSON object inside the engine's DOM. Opaque here: the engine TU decides
// what it is. A view, not an owner - it lives until the next
// `parseJsonObject` on the same thread.
struct DomObject;

// The typed record fast path: the document's root as an object view, or
// std::nullopt when the engine refused the text (malformed input, a duplicate
// key, a shape it cannot reproduce exactly) or the root is not an object. The
// caller then re-runs the hand-written reader, which throws the canonical
// ParseError (same message, same byte offset).
//
// The readers below are the DOM siblings of `numberField` / `stringField` /
// `boolField` / `numberArrayField` / `stringArrayField` / `boolArrayField` /
// `recordField` / `requireField` / `findField`: they throw the same ParseError
// messages and return the same values, but convert straight out of the DOM
// instead of materialising a `Value` node per element. A JSON array of 50,000
// numbers therefore costs one `std::vector<double>`, not 50,000 fat nodes.
std::optional<const DomObject*> parseJsonObject(const std::string& text);

// The pre-validated sibling of `parseJsonObject`: the same engine parse and
// the same `std::nullopt` contract, but without the `validateDocument` walk
// (duplicate-key scan / BIGINT guard). Call ONLY with a stream-delivered
// slice (cp3/std/json_stream.hpp): the scanner has already validated the
// slice's structure and rejected duplicate keys in every object it contains,
// so re-walking the DOM for them is redundant. Number magnitude needs no
// scan either: `gParser` runs with `number_as_string` never enabled, so an
// integer beyond 64 bits (BIGINT_ERROR) or a float overflow is an engine
// parse error here, never a BIGINT element in the DOM - such slices return
// std::nullopt and take the same hand-written-reader fallback as
// `parseJsonObject`. Arbitrary text must use `parseJsonObject` instead.
std::optional<const DomObject*> parseJsonObjectPrevalidated(const std::string& text);
double domNumber(const DomObject& object, const char* name);
std::string domString(const DomObject& object, const char* name);
bool domBool(const DomObject& object, const char* name);
std::vector<double> domNumberArray(const DomObject& object, const char* name);
std::vector<std::string> domStringArray(const DomObject& object,
                                        const char* name);
std::vector<bool> domBoolArray(const DomObject& object, const char* name);
const DomObject* domRecord(const DomObject& object, const char* name);
const Value& domRequire(const DomObject& object, const char* name);
const Value* domFind(const DomObject& object, const char* name);
// v0.3.0 §3.7: the exact decimal text of a number field, for integer-typed
// slots. INT64/UINT64 elements render their exact integer text; a DOUBLE
// element (the JSON text had a fraction/exponent form, or the integer is
// beyond 64-bit) throws NeedsExactText so the record parse re-runs the
// hand-written reader over the source text, which keeps the raw token. The
// array sibling maps the same rule over every element.
std::string domNumberText(const DomObject& object, const char* name);
std::vector<std::string> domNumberTextArray(const DomObject& object,
                                            const char* name);
// The same exact integers without the text round-trip: an INT64/UINT64 tape
// element already carries the exact value, so `domInteger` hands it to the
// caller tagged by tape type and the caller range-checks it against the
// target integer type directly. Same errors as `domNumberText` (missing
// field, `expected a number` / `expected an array`, and NeedsExactText for a
// DOUBLE element); `domNumberTextArray` keeps its scan-then-convert order
// because the array form collects every element before returning.
struct DomInteger {
    bool isUint64 = false;
    std::int64_t int64 = 0;
    std::uint64_t uint64 = 0;
};
DomInteger domInteger(const DomObject& object, const char* name);
Array<std::int64_t> domI64Array(const DomObject& object, const char* name);
std::vector<DomInteger> domIntegerArray(const DomObject& object,
                                        const char* name);

inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// v0.3.0 §3.7: the exact decimal text of a JSON number, converted to an
// integer-typed slot. A fraction form whose mathematical value is not an
// integer throws SyntaxError; an integer value outside T's range throws
// RangeError naming the field and the range. The text is the raw JSON token
// (validated by the parser), so the conversion never loses information.
struct NeedsExactText {};

template <class T>
T jsonIntegerFromText(const std::string& text, const char* name) {
    const auto failFraction = [name]() {
        throw ::cp3::SyntaxError(std::string("field '") + name +
                                 "' is not an integer");
    };
    const auto failRange = [name]() {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range [" +
                                ::cp3::runtime::toString(std::numeric_limits<T>::min()) +
                                ", " + ::cp3::runtime::toString(std::numeric_limits<T>::max()) + "]");
    };
    // Move the decimal point in the digit sequence before accumulating.
    // This also handles a significand larger than u128 that is scaled down.
    std::string digits;
    std::size_t i = 0;
    const bool negative = !text.empty() && text.front() == '-';
    if (negative) ++i;
    while (i < text.size() && isDigit(text[i])) digits += text[i++];
    std::size_t decimal = digits.size();
    if (i < text.size() && text[i] == '.') {
        ++i;
        while (i < text.size() && isDigit(text[i])) digits += text[i++];
    }
    const std::size_t first = digits.find_first_not_of('0');
    if (first == std::string::npos) return T{0};

    if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        const bool subtract = text[i] == '-';
        if (text[i] == '+' || subtract) ++i;
        const std::size_t cap = digits.size() + 40;
        std::size_t exponent = 0;
        for (; i < text.size(); ++i) {
            const unsigned digit = static_cast<unsigned>(text[i] - '0');
            if (exponent > (cap - digit) / 10) {
                exponent = cap;
                break;
            }
            exponent = exponent * 10 + digit;
        }
        if (subtract) {
            if (exponent >= decimal) failFraction();
            decimal -= exponent;
        } else {
            decimal += exponent;
        }
    }
    if (decimal <= first ||
        (decimal < digits.size() && digits.find_first_not_of('0', decimal) != std::string::npos)) {
        failFraction();
    }

    const unsigned __int128 limit = negative
        ? 0 - static_cast<unsigned __int128>(std::numeric_limits<T>::min())
        : static_cast<unsigned __int128>(std::numeric_limits<T>::max());
    if (decimal - first > 39) failRange();
    unsigned __int128 value = 0;
    for (std::size_t j = first; j < decimal; ++j) {
        const unsigned digit = j < digits.size() ? static_cast<unsigned>(digits[j] - '0') : 0;
        if (digit > limit || value > (limit - digit) / 10) failRange();
        value = value * 10 + digit;
    }
    if (negative) {
        // Avoid negating the signed minimum.
        return static_cast<T>(0) - static_cast<T>(value - 1) - static_cast<T>(1);
    }
    return static_cast<T>(value);
}

// The INT64/UINT64 fast path for `jsonIntegerFromText`: the tape value is
// already an exact integer (text rendering of it has no fraction/exponent, so
// the SyntaxError branch above is unreachable), so only the range check
// remains. The RangeError construction is byte-identical to `failRange`
// above - same type, same field name, same "[min, max]" rendering.
template <class T>
T jsonIntegerFromDom(const DomInteger& value, const char* name) {
    const auto failRange = [name]() {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range [" +
                                ::cp3::runtime::toString(std::numeric_limits<T>::min()) +
                                ", " + ::cp3::runtime::toString(std::numeric_limits<T>::max()) + "]");
    };
    if (value.isUint64) {
        if (static_cast<unsigned __int128>(value.uint64) >
            static_cast<unsigned __int128>(std::numeric_limits<T>::max())) {
            failRange();
        }
        return static_cast<T>(value.uint64);
    }
    const std::int64_t v = value.int64;
    if constexpr (std::is_unsigned_v<T>) {
        if (v < 0) failRange();
        if (static_cast<unsigned __int128>(static_cast<std::uint64_t>(v)) >
            static_cast<unsigned __int128>(std::numeric_limits<T>::max())) {
            failRange();
        }
        return static_cast<T>(v);
    } else {
        if (static_cast<__int128>(v) <
                static_cast<__int128>(std::numeric_limits<T>::min()) ||
            static_cast<__int128>(v) >
                static_cast<__int128>(std::numeric_limits<T>::max())) {
            failRange();
        }
        return static_cast<T>(v);
    }
}

inline void appendUtf8(unsigned code, std::string& out) {
    if (code < 0x80u) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (code >> 6)));
        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xE0u | (code >> 12)));
        out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
    }
}

}  // namespace parse_detail

// A recursive-descent JSON reader over one text. `parseDocument` accepts
// exactly one value plus trailing whitespace; anything else is a ParseError.
class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {
        // Strip a leading UTF-8 BOM: hand-touched `package.json` files
        // routinely ship one and the JSON spec forbids it as a content
        // character; treat it as insignificant encoding instead.
        if (text_.size() >= 3 &&
            static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB &&
            static_cast<unsigned char>(text_[2]) == 0xBF) {
            pos_ = 3;
        }
    }

    Value parseDocument() {
        skipSpace();
        Value v = parseValue();
        skipSpace();
        if (pos_ != text_.size()) fail("unexpected trailing characters");
        return v;
    }

private:
    [[noreturn]] void fail(const char* what) const {
        throw ParseError(std::string("invalid JSON: ") + what + " at offset " +
                         std::to_string(pos_));
    }

    [[noreturn]] void fail(const std::string& what) const {
        throw ParseError(std::string("invalid JSON: ") + what + " at offset " +
                         std::to_string(pos_));
    }

    void skipSpace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return;
            ++pos_;
        }
    }

    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

    bool consume(const char* word) {
        const std::size_t n = std::char_traits<char>::length(word);
        if (text_.compare(pos_, n, word) != 0) return false;
        pos_ += n;
        return true;
    }

    Value parseValue() {
        const char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return value(parseStringLiteral());
        if (c == 't' && consume("true")) return value(true);
        if (c == 'f' && consume("false")) return value(false);
        if (c == 'n' && consume("null")) return nullValue();
        if (c == '-' || parse_detail::isDigit(c)) {
            const std::size_t start = pos_;
            Value out = value(parseNumberLiteral());
            // v0.3.0 §3.7: keep the raw number token so integer-typed fields
            // convert exactly (the double alone cannot represent > 2^53).
            out.text = text_.substr(start, pos_ - start);
            return out;
        }
        fail("unexpected character");
    }

    Value parseObject() {
        ++pos_;  // '{'
        Value out;
        out.kind = Value::Kind::Object;
        skipSpace();
        if (peek() == '}') {
            ++pos_;
            return out;
        }
        while (true) {
            skipSpace();
            if (peek() != '"') fail("expected a string key");
            std::string key = parseStringLiteral();
            // A duplicate key throws (STDLIB spec): never first/last-writer-wins.
            for (const Value::Field& entry : out.fields) {
                if (entry.key == key) fail("duplicate key '" + key + "'");
            }
            skipSpace();
            if (peek() != ':') fail("expected ':'");
            ++pos_;
            skipSpace();
            out.fields.emplace_back(std::move(key), parseValue());
            skipSpace();
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == '}') {
                ++pos_;
                return out;
            }
            fail("expected ',' or '}'");
        }
    }

    Value parseArray() {
        ++pos_;  // '['
        Value out;
        out.kind = Value::Kind::Array;
        skipSpace();
        if (peek() == ']') {
            ++pos_;
            return out;
        }
        while (true) {
            skipSpace();
            out.items.push_back(parseValue());
            skipSpace();
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == ']') {
                ++pos_;
                return out;
            }
            fail("expected ',' or ']'");
        }
    }

    double parseNumberLiteral() {
        const std::size_t start = pos_;
        if (peek() == '-') ++pos_;
        if (!parse_detail::isDigit(peek())) fail("expected a digit");
        while (parse_detail::isDigit(peek())) ++pos_;
        if (peek() == '.') {
            ++pos_;
            if (!parse_detail::isDigit(peek())) fail("expected a fraction digit");
            while (parse_detail::isDigit(peek())) ++pos_;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') ++pos_;
            if (!parse_detail::isDigit(peek())) fail("expected an exponent digit");
            while (parse_detail::isDigit(peek())) ++pos_;
        }
        // The token above is already validated against the JSON number
        // grammar, so this is a pure decimal -> double conversion over the
        // exact [start, pos_) span (fast_float never reads past `last`).
        // IEEE-754 round-to-nearest-even, exactly like strtod in the "C"
        // locale, which is also the ECMAScript Number semantics: overflow
        // yields +/-Infinity, underflow yields +/-0 (so -0 survives), and
        // subnormals are correctly rounded. result_out_of_range is
        // therefore accepted, not a parse error (this vendored fast_float
        // reports overflow/underflow in the value itself and leaves ec
        // clear; accepting the code keeps the contract if it is updated).
        double parsed = 0.0;
        const fast_float::from_chars_result result = fast_float::from_chars(
            text_.data() + start, text_.data() + pos_, parsed);
        if ((result.ec != std::errc() &&
             result.ec != std::errc::result_out_of_range) ||
            result.ptr != text_.data() + pos_) {
            fail("invalid number");
        }
        return parsed;
    }

    unsigned readHex4() {
        if (pos_ + 4u > text_.size()) fail("truncated \\u escape");
        unsigned code = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit =
                parse_detail::hexDigit(text_[pos_ + static_cast<std::size_t>(i)]);
            if (digit < 0) fail("bad \\u escape");
            code = code * 16u + static_cast<unsigned>(digit);
        }
        pos_ += 4u;
        return code;
    }

    void appendEscapedUtf8(std::string& out) {
        unsigned code = readHex4();
        if (code >= 0xD800u && code <= 0xDBFFu && pos_ + 1u < text_.size() &&
            text_[pos_] == '\\' && text_[pos_ + 1u] == 'u') {
            const std::size_t saved = pos_;
            pos_ += 2u;
            const unsigned low = readHex4();
            if (low >= 0xDC00u && low <= 0xDFFFu) {
                code = 0x10000u + ((code - 0xD800u) << 10) + (low - 0xDC00u);
            } else {
                pos_ = saved;  // not a pair: keep the raw code point
            }
        }
        parse_detail::appendUtf8(code, out);
    }

    std::string parseStringLiteral() {
        ++pos_;  // '"'
        std::string out;
        while (true) {
            if (pos_ >= text_.size()) fail("unterminated string");
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) fail("unterminated escape");
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': appendEscapedUtf8(out); break;
                default: fail("unknown escape");
            }
        }
    }

    const std::string& text_;
    std::size_t pos_ = 0;
};

inline Value parseText(const std::string& text) {
    // Fast path: the simdjson engine does the structural scan, the string
    // decoding and the number tokenization in one pass. The engine is eager
    // and total, so anything it accepts is byte-identical in shape to what
    // the hand-written reader builds (the same Value tree, the same number
    // doubles, the same decoded strings).
    if (std::optional<Value> fast = parse_detail::parseJsonDocument(text)) {
        return std::move(*fast);
    }
    // The engine refused (malformed input, a duplicate key, or an engine
    // condition this code cannot reproduce exactly): the hand-written reader
    // re-derives the same Value, or throws the canonical ParseError with the
    // same message and the same byte offset as always. Error-path cost is
    // the price of never having to map engine errors onto CP3 diagnostics.
    return Parser(text).parseDocument();
}

inline void requireKind(const Value& v, Value::Kind kind, const char* what) {
    if (v.kind != kind) {
        throw ParseError(std::string("expected ") + what);
    }
}

inline double parseNumber(const std::string& text) {
    const Value root = parseText(text);
    requireKind(root, Value::Kind::Number, "a number");
    return root.number;
}

inline bool parseBoolean(const std::string& text) {
    const Value root = parseText(text);
    requireKind(root, Value::Kind::Bool, "a boolean");
    return root.boolean;
}

inline std::string parseString(const std::string& text) {
    const Value root = parseText(text);
    requireKind(root, Value::Kind::String, "a string");
    return root.text;
}

// One array element conversion; codegen instantiates it for the element types
// the docs surface allows (`number`, `string`, `boolean`).
template <class T>
T convertElement(const Value&) {
    throw ParseError("unsupported JSON element type");
}

template <>
inline double convertElement<double>(const Value& v) {
    requireKind(v, Value::Kind::Number, "a number");
    return v.number;
}

template <>
inline std::string convertElement<std::string>(const Value& v) {
    requireKind(v, Value::Kind::String, "a string");
    return v.text;
}

template <>
inline bool convertElement<bool>(const Value& v) {
    requireKind(v, Value::Kind::Bool, "a boolean");
    return v.boolean;
}

template <class T>
Array<T> parseArray(const std::string& text) {
    const Value root = parseText(text);
    requireKind(root, Value::Kind::Array, "an array");
    std::vector<T> out;
    out.reserve(root.items.size());
    for (const Value& item : root.items) {
        out.push_back(convertElement<T>(item));
    }
    return makeArray<T>(std::move(out));
}

// =============================================================================
// Record shapes (the generated `JSON.parse<T>` builder surface)
// =============================================================================

// The object a generated record builder reads. Two flavours, same contract:
//   * a node of the materialised `Value` tree (`Fields`) - the untyped
//     reader, a nested value the builder already holds, and `verify`;
//   * a borrowed view of the engine's DOM (`parse_detail::DomObject`) - the
//     typed `JSON.parse<T>` fast path, which reads the declared fields
//     straight out of the engine and never materialises the tree. A 50,000
//     element number array costs one `std::vector<double>` instead of 50,000
//     `Value` nodes.
// A view, not an owner: it stays valid for the builder call that receives it.
class Record {
public:
    Record() = default;
    Record(const Fields& fields) : fields_(&fields) {}
    explicit Record(const parse_detail::DomObject* dom) : dom_(dom) {}

    const Fields* tree() const { return fields_; }
    const parse_detail::DomObject* dom() const { return dom_; }

    // Sequential-scan cursor for the tree flavour, mirroring the DOM
    // flavour's `cursor` in parse.cpp: the tape/field position just past
    // the field the previous lookup found. Generated builders read fields
    // in declaration order, so an in-order read never re-compares the
    // prefix already passed; an out-of-order read wraps to the disjoint
    // prefix segment, so every key is still compared at most once and the
    // result is exactly the from-begin scan's. Mutable because builders
    // hold the Record by const& for the whole build; a Record is built
    // fresh per object and used by one builder call on one thread.
    std::size_t treeCursor() const { return treeCursor_; }
    void setTreeCursor(std::size_t cursor) const { treeCursor_ = cursor; }

private:
    const Fields* fields_ = nullptr;
    const parse_detail::DomObject* dom_ = nullptr;
    mutable std::size_t treeCursor_ = 0;
};

// The tree flavour's named lookup: the field named `name`, or nullptr when
// absent. Keys are unique (the reader rejects duplicates), so the two
// segments [cursor, size) and [0, cursor) hold at most one match between
// them and the first hit is the only match a from-begin scan would return.
inline const Value* findTreeField(const Record& record, const char* name) {
    const Fields& fields = *record.tree();
    const std::size_t size = fields.size();
    const std::size_t start = record.treeCursor() < size ? record.treeCursor() : 0;
    for (std::size_t i = start; i < size; ++i) {
        if (fields[i].key == name) {
            record.setTreeCursor(i + 1);
            return &fields[i].value;
        }
    }
    for (std::size_t i = 0; i < start; ++i) {
        if (fields[i].key == name) {
            record.setTreeCursor(i + 1);
            return &fields[i].value;
        }
    }
    record.setTreeCursor(0);  // absent: next lookup is the from-begin scan
    return nullptr;
}

inline const Value& requireField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::domRequire(*dom, name);
    }
    if (const Value* found = findTreeField(record, name)) return *found;
    throw ParseError(std::string("missing field '") + name + "'");
}

inline double numberField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::domNumber(*dom, name);
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Number, "a number");
    return v.number;
}

inline std::string stringField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::domString(*dom, name);
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::String, "a string");
    return v.text;
}

inline bool boolField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::domBool(*dom, name);
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Bool, "a boolean");
    return v.boolean;
}

inline Array<double> numberArrayField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return makeArray<double>(parse_detail::domNumberArray(*dom, name));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Array, "an array");
    std::vector<double> out;
    out.reserve(v.items.size());
    for (const Value& item : v.items) out.push_back(convertElement<double>(item));
    return makeArray<double>(std::move(out));
}

inline Array<std::string> stringArrayField(const Record& record,
                                           const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return makeArray<std::string>(parse_detail::domStringArray(*dom, name));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Array, "an array");
    std::vector<std::string> out;
    out.reserve(v.items.size());
    for (const Value& item : v.items) out.push_back(convertElement<std::string>(item));
    return makeArray<std::string>(std::move(out));
}

inline Array<bool> boolArrayField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return makeArray<bool>(parse_detail::domBoolArray(*dom, name));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Array, "an array");
    std::vector<bool> out;
    out.reserve(v.items.size());
    for (const Value& item : v.items) out.push_back(convertElement<bool>(item));
    return makeArray<bool>(std::move(out));
}

// =============================================================================
// v0.3.0 §3.7: integer- and float-typed fields
// =============================================================================
// A native integer slot converts the field's exact decimal text: a fraction
// form whose mathematical value is not an integer throws SyntaxError; a value
// outside the type's range throws RangeError naming the field and the range.
// A float slot accepts any decimal text `f64` can hold (RangeError beyond),
// and `f32` additionally range-checks the narrower width. On the DOM fast
// path an INT64/UINT64 element is exact; a DOUBLE element (the JSON text had a
// fraction/exponent form, or the integer is beyond 64-bit) throws
// NeedsExactText and the record parse re-runs the hand-written reader over the
// source text, which keeps the raw token.

// The double fallback for a synthesized Value (no raw text): the same rules
// against the double's own value.
template <class T>
T jsonIntegerFromDouble(double d, const char* name) {
    if (std::trunc(d) != d) {
        throw ::cp3::SyntaxError(std::string("field '") + name +
                                 "' is not an integer");
    }
    if constexpr (sizeof(T) >= 16) {
        const long double limit = std::ldexp(1.0L, 127);
        if (static_cast<long double>(d) >= limit ||
            static_cast<long double>(d) <= -limit) {
            throw ::cp3::RangeError(std::string("field '") + name +
                                    "' is out of range");
        }
    } else if constexpr (std::is_signed_v<T>) {
        if constexpr (sizeof(T) >= 8) {
            if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) {
                throw ::cp3::RangeError(std::string("field '") + name +
                                        "' is out of range");
            }
        } else {
            const long double limit = std::ldexp(1.0L, sizeof(T) * 8 - 1);
            if (static_cast<long double>(d) >= limit ||
                static_cast<long double>(d) <= -limit) {
                throw ::cp3::RangeError(std::string("field '") + name +
                                        "' is out of range");
            }
        }
    } else {
        const long double limit = std::ldexp(1.0L, sizeof(T) * 8);
        if (d < 0.0 || static_cast<long double>(d) >= limit) {
            throw ::cp3::RangeError(std::string("field '") + name +
                                    "' is out of range");
        }
    }
    return static_cast<T>(d);
}

// One `Value` (tree path or optional-field probe) -> the integer type.
template <class T>
T jsonIntegerFromValue(const Value& v, const char* name) {
    if (!v.text.empty()) return parse_detail::jsonIntegerFromText<T>(v.text, name);
    return jsonIntegerFromDouble<T>(v.number, name);
}

template <class T>
T intField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::jsonIntegerFromDom<T>(
            parse_detail::domInteger(*dom, name), name);
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Number, "a number");
    return jsonIntegerFromValue<T>(v, name);
}

// `f64` slot: any decimal text `f64` can hold; a magnitude beyond the f64
// range throws RangeError naming the field.
inline double floatField(const Record& record, const char* name) {
    double d;
    if (const parse_detail::DomObject* dom = record.dom()) {
        d = parse_detail::domNumber(*dom, name);
    } else {
        const Value& v = requireField(record, name);
        requireKind(v, Value::Kind::Number, "a number");
        d = v.number;
    }
    if (!std::isfinite(d)) {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range");
    }
    return d;
}

// `f32` slot: the f64 value, range-checked against the narrower width.
inline float f32Field(const Record& record, const char* name) {
    const double d = floatField(record, name);
    const float f = static_cast<float>(d);
    if (!std::isfinite(f)) {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range");
    }
    return f;
}

template <class T>
Array<T> intArrayField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        if constexpr (std::is_same_v<T, std::int64_t>) {
            return parse_detail::domI64Array(*dom, name);
        }
        const std::vector<parse_detail::DomInteger> values =
            parse_detail::domIntegerArray(*dom, name);
        std::vector<T> out;
        out.reserve(values.size());
        for (const parse_detail::DomInteger& value : values) {
            out.push_back(parse_detail::jsonIntegerFromDom<T>(value, name));
        }
        return makeArray<T>(std::move(out));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Array, "an array");
    std::vector<T> out;
    out.reserve(v.items.size());
    for (const Value& item : v.items) {
        requireKind(item, Value::Kind::Number, "a number");
        out.push_back(jsonIntegerFromValue<T>(item, name));
    }
    return makeArray<T>(std::move(out));
}

inline Array<double> floatArrayField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        const std::vector<double> values =
            parse_detail::domNumberArray(*dom, name);
        for (double d : values) {
            if (!std::isfinite(d)) {
                throw ::cp3::RangeError(std::string("field '") + name +
                                        "' is out of range");
            }
        }
        return makeArray<double>(std::move(values));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Array, "an array");
    std::vector<double> out;
    out.reserve(v.items.size());
    for (const Value& item : v.items) {
        requireKind(item, Value::Kind::Number, "a number");
        if (!std::isfinite(item.number)) {
            throw ::cp3::RangeError(std::string("field '") + name +
                                    "' is out of range");
        }
        out.push_back(item.number);
    }
    return makeArray<double>(std::move(out));
}

inline Array<float> f32ArrayField(const Record& record, const char* name) {
    const Array<double> values = floatArrayField(record, name);
    std::vector<float> out;
    out.reserve(values->size());
    for (std::size_t i = 0; i < values->size(); ++i) {
        const float f = static_cast<float>((*values)[i]);
        if (!std::isfinite(f)) {
            throw ::cp3::RangeError(std::string("field '") + name +
                                    "' is out of range");
        }
        out.push_back(f);
    }
    return makeArray<float>(std::move(out));
}

// The named wrappers the generated builder spells (`<type>Field` /
// `<type>ArrayField`): the builder call carries no template arguments.
inline std::int8_t i8Field(const Record& r, const char* n) {
    return intField<std::int8_t>(r, n);
}
inline std::int16_t i16Field(const Record& r, const char* n) {
    return intField<std::int16_t>(r, n);
}
inline std::int32_t i32Field(const Record& r, const char* n) {
    return intField<std::int32_t>(r, n);
}
inline std::int64_t i64Field(const Record& r, const char* n) {
    return intField<std::int64_t>(r, n);
}
inline __int128 i128Field(const Record& r, const char* n) {
    return intField<__int128>(r, n);
}
inline std::uint8_t u8Field(const Record& r, const char* n) {
    return intField<std::uint8_t>(r, n);
}
inline std::uint16_t u16Field(const Record& r, const char* n) {
    return intField<std::uint16_t>(r, n);
}
inline std::uint32_t u32Field(const Record& r, const char* n) {
    return intField<std::uint32_t>(r, n);
}
inline std::uint64_t u64Field(const Record& r, const char* n) {
    return intField<std::uint64_t>(r, n);
}
inline unsigned __int128 u128Field(const Record& r, const char* n) {
    return intField<unsigned __int128>(r, n);
}
inline std::ptrdiff_t isizeField(const Record& r, const char* n) {
    return intField<std::ptrdiff_t>(r, n);
}
inline std::size_t usizeField(const Record& r, const char* n) {
    return intField<std::size_t>(r, n);
}
inline double f64Field(const Record& r, const char* n) {
    return floatField(r, n);
}
inline Array<std::int8_t> i8ArrayField(const Record& r, const char* n) {
    return intArrayField<std::int8_t>(r, n);
}
inline Array<std::int16_t> i16ArrayField(const Record& r, const char* n) {
    return intArrayField<std::int16_t>(r, n);
}
inline Array<std::int32_t> i32ArrayField(const Record& r, const char* n) {
    return intArrayField<std::int32_t>(r, n);
}
inline Array<std::int64_t> i64ArrayField(const Record& r, const char* n) {
    return intArrayField<std::int64_t>(r, n);
}
inline Array<__int128> i128ArrayField(const Record& r, const char* n) {
    return intArrayField<__int128>(r, n);
}
inline Array<std::uint8_t> u8ArrayField(const Record& r, const char* n) {
    return intArrayField<std::uint8_t>(r, n);
}
inline Array<std::uint16_t> u16ArrayField(const Record& r, const char* n) {
    return intArrayField<std::uint16_t>(r, n);
}
inline Array<std::uint32_t> u32ArrayField(const Record& r, const char* n) {
    return intArrayField<std::uint32_t>(r, n);
}
inline Array<std::uint64_t> u64ArrayField(const Record& r, const char* n) {
    return intArrayField<std::uint64_t>(r, n);
}
inline Array<unsigned __int128> u128ArrayField(const Record& r, const char* n) {
    return intArrayField<unsigned __int128>(r, n);
}
inline Array<std::ptrdiff_t> isizeArrayField(const Record& r, const char* n) {
    return intArrayField<std::ptrdiff_t>(r, n);
}
inline Array<std::size_t> usizeArrayField(const Record& r, const char* n) {
    return intArrayField<std::size_t>(r, n);
}
inline Array<double> f64ArrayField(const Record& r, const char* n) {
    return floatArrayField(r, n);
}

// The optional-field wrappers: the inline record builder holds a `Value*` for
// a present optional member, so the same conversions take a `Value`. They also
// perform the number kind check.
template <class T>
T intValue(const Value& v, const char* name) {
    requireKind(v, Value::Kind::Number, "a number");
    return jsonIntegerFromValue<T>(v, name);
}

inline double f64Value(const Value& v, const char* name) {
    requireKind(v, Value::Kind::Number, "a number");
    if (!std::isfinite(v.number)) {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range");
    }
    return v.number;
}

inline float f32Value(const Value& v, const char* name) {
    const float f = static_cast<float>(f64Value(v, name));
    if (!std::isfinite(f)) {
        throw ::cp3::RangeError(std::string("field '") + name +
                                "' is out of range");
    }
    return f;
}

template <class T>
T nativeNumberValue(const Value& value, const char* name) {
    if constexpr (std::is_same_v<T, float>) return f32Value(value, name);
    else if constexpr (std::is_same_v<T, double>) return f64Value(value, name);
    else return intValue<T>(value, name);
}

template <class T>
Array<T> nativeNumberArrayValue(const Value& value, const char* name) {
    requireKind(value, Value::Kind::Array, "an array");
    std::vector<T> out;
    out.reserve(value.items.size());
    for (const Value& element : value.items) out.push_back(nativeNumberValue<T>(element, name));
    return makeArray<T>(std::move(out));
}

template <class T>
T parseNativeNumber(const std::string& text) {
    return nativeNumberValue<T>(Parser(text).parseDocument(), "$");
}

template <class T>
Array<T> parseNativeNumberArray(const std::string& text) {
    return nativeNumberArrayValue<T>(Parser(text).parseDocument(), "$");
}

template <class T>
bool verifyNativeNumber(const std::string& text) {
    try { (void)parseNativeNumber<T>(text); return true; }
    catch (...) { return false; }
}

template <class T>
bool verifyNativeNumberArray(const std::string& text) {
    try { (void)parseNativeNumberArray<T>(text); return true; }
    catch (...) { return false; }
}

inline std::int8_t i8Value(const Value& v, const char* n) {
    return intValue<std::int8_t>(v, n);
}
inline std::int16_t i16Value(const Value& v, const char* n) {
    return intValue<std::int16_t>(v, n);
}
inline std::int32_t i32Value(const Value& v, const char* n) {
    return intValue<std::int32_t>(v, n);
}
inline std::int64_t i64Value(const Value& v, const char* n) {
    return intValue<std::int64_t>(v, n);
}
inline __int128 i128Value(const Value& v, const char* n) {
    return intValue<__int128>(v, n);
}
inline std::uint8_t u8Value(const Value& v, const char* n) {
    return intValue<std::uint8_t>(v, n);
}
inline std::uint16_t u16Value(const Value& v, const char* n) {
    return intValue<std::uint16_t>(v, n);
}
inline std::uint32_t u32Value(const Value& v, const char* n) {
    return intValue<std::uint32_t>(v, n);
}
inline std::uint64_t u64Value(const Value& v, const char* n) {
    return intValue<std::uint64_t>(v, n);
}
inline unsigned __int128 u128Value(const Value& v, const char* n) {
    return intValue<unsigned __int128>(v, n);
}
inline std::ptrdiff_t isizeValue(const Value& v, const char* n) {
    return intValue<std::ptrdiff_t>(v, n);
}
inline std::size_t usizeValue(const Value& v, const char* n) {
    return intValue<std::size_t>(v, n);
}

// =============================================================================
// `JSON.verify<T>(text)` — the boolean sibling of parseRecord (and of the
// primitive readers). The same text requirements and the same generated
// builder, folded into `bool`: any failure (invalid JSON, missing or
// mistyped field, duplicate key) is `false`, never a throw.
template <class F>
auto verifyRecord(const std::string& text, F build)
    -> std::optional<decltype(build(std::declval<const Record&>()))> {
    try {
        if (const std::optional<const parse_detail::DomObject*> dom =
                parse_detail::parseJsonObject(text)) {
            try {
                return build(Record(*dom));
            } catch (const parse_detail::NeedsExactText&) {
                // v0.3.0 §3.7: re-run the exact reader below.
            }
        }
        const Value root = Parser(text).parseDocument();
        requireKind(root, Value::Kind::Object, "an object");
        return build(Record(root.fields));
    } catch (const std::exception&) {
        return std::nullopt;
    } catch (...) {
        return std::nullopt;  // verify never throws
    }
}

inline bool verifyNumber(const std::string& text) {
    try {
        (void)parseNumber(text);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool verifyString(const std::string& text) {
    try {
        (void)parseString(text);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool verifyBoolean(const std::string& text) {
    try {
        (void)parseBoolean(text);
        return true;
    } catch (...) {
        return false;
    }
}

template <class T>
inline bool verifyArray(const std::string& text) {
    try {
        (void)parseArray<T>(text);
        return true;
    } catch (...) {
        return false;
    }
}

// One nested record field: the value must be an object; the generated
// builder reads it with the same surface as parseRecord. The builder
// receives the object's fields and returns the constructed value.
template <class F>
auto recordField(const Record& record, const char* name, F build) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return build(Record(parse_detail::domRecord(*dom, name)));
    }
    const Value& v = requireField(record, name);
    requireKind(v, Value::Kind::Object, "an object");
    return build(Record(v.fields));
}

// One nested record value: the same contract as recordField, for a value the
// generated builder already holds (an optional field that is present).
template <class F>
auto recordValue(const Value& v, F build) {
    requireKind(v, Value::Kind::Object, "an object");
    return build(Record(v.fields));
}

// The named field of an object, or nullptr when absent. An absent declared
// optional field is represented as `undefined`; a present one still runs
// through the ordinary kind check (a kind mismatch throws).
inline const Value* findField(const Record& record, const char* name) {
    if (const parse_detail::DomObject* dom = record.dom()) {
        return parse_detail::domFind(*dom, name);
    }
    return findTreeField(record, name);
}

// The validated parse: the text must be an object; the generated builder then
// extracts every declared field (and throws on a missing/mistyped one).
//
// Fast path: the engine validates the text and the builder reads the declared
// fields straight out of the DOM (no `Value` tree - see `Record`). Anything
// the engine refuses (malformed input, a duplicate key anywhere in the
// document, a root that is not an object) re-runs the hand-written reader on
// the same text, which throws the canonical ParseError with the same message
// and byte offset as always. Valid input never reaches it.
template <class F>
auto parseRecord(const std::string& text, F build) {
    if (const std::optional<const parse_detail::DomObject*> dom =
            parse_detail::parseJsonObject(text)) {
        try {
            return build(Record(*dom));
        } catch (const parse_detail::NeedsExactText&) {
            // v0.3.0 §3.7: a DOUBLE element in an integer-typed slot - the
            // exact decimal text is only available from the hand-written
            // reader. Re-run over the source text (the fast path stays for
            // INT64/UINT64 documents).
        }
    }
    const Value root = Parser(text).parseDocument();
    requireKind(root, Value::Kind::Object, "an object");
    return build(Record(root.fields));
}

// The streamer's record parse: `parseRecord` over a slice the streaming
// scanner already validated (structure + duplicate keys, cp3/std/
// json_stream.hpp), so the engine fast path skips its `validateDocument`
// walk via `parseJsonObjectPrevalidated`. Everything else is `parseRecord`
// verbatim - the same DOM readers and error phrases, and the same
// hand-written-reader fallback for anything the engine refuses (invalid
// UTF-8 / control characters, number overflow, a non-object root, or a
// DOUBLE element in an integer slot). Never call with unvalidated text:
// duplicate keys would go unreported on the fast path.
template <class F>
auto parseRecordPrevalidated(const std::string& text, F build) {
    if (const std::optional<const parse_detail::DomObject*> dom =
            parse_detail::parseJsonObjectPrevalidated(text)) {
        try {
            return build(Record(*dom));
        } catch (const parse_detail::NeedsExactText&) {
            // Same exact-text fallback as parseRecord.
        }
    }
    const Value root = Parser(text).parseDocument();
    requireKind(root, Value::Kind::Object, "an object");
    return build(Record(root.fields));
}

}  // namespace cp3::runtime::json
