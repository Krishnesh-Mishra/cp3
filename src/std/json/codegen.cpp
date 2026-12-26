// =============================================================================
// src/std/json/codegen.cpp - `std/json` lowering: stringify + parse + records.
//
// `JSON.stringify(value[, indent])`: scalars lower to the runtime's dedicated
// overloads, an array value to the `Array<E>` template, and a composite
// literal (array, object, any nesting of them) in compact form through the
// typed direct-append path (`appendJsonValue`/`appendJsonString`) when every
// leaf is provably a scalar, a native-numeric row, a primitive array or a
// nested plain object shape; anything else - and every pretty form - keeps
// the dynamic value tree (`value`/`arrayValue`/`objectValue`) into
// `stringify(Value, indent)`.
//
// `JSON.parse<T>(text)`: `number`, `string` and `boolean` lower to the
// primitive readers and `number[]`/`string[]`/`boolean[]` to `parseArray<T>`;
// an interface T takes the record path; an inline object annotation
// (`parse<{ x: number }>`) takes the same record path over a generated
// struct for the annotation's shape: a plain object shape of primitives,
// one-level primitive arrays, or nested plain records lowers through the
// value-shape machinery (a `$o{...}` struct, exactly like an object-shape
// literal); a shape with `?:` members is spelled by the object model's field
// struct instead. Optional members (`?:`, `| undefined`, `T?`) that the JSON
// text omits are absent with no error; every other missing member throws.
// Extra keys in the JSON text are ignored, keys match case-sensitively, and
// a duplicate key anywhere throws (as the shared reader enforces). The
// unit's interface declarations are registered up front (collectJsonShapes)
// and a record shape is reified only
// when some `JSON.parse<T>` names it (usage-based reification, STDLIB docs
// §04): the C++ struct materializes into the decls section on first use, and
// the generated builder extracts every declared field at run time, throwing
// `json::ParseError` on a missing or mistyped one.
//
// A registered shape also carries the label sema computed for it
// (makeObjectType/typeKey in src/sema/src/checks/type_check.cpp), so a later
// `u.id` on the parsed value lowers to a plain C++ member read
// (emitJsonMember). A shape sema labels differently (interface methods, deep
// field types) reports an unsupported-shape error at the parse site.
//
// A non-literal object value (`let o = { id: 1 }; JSON.stringify(o)`) lowers
// through the generated `$o{...}` field list into the same dynamic value tree.
// Everything without a JSON spelling (untyped `parse`, class/interface
// receivers, optional/complex fields, cross-module shapes) reports a real
// compile error instead of a skip.
// =============================================================================
#include "detail/generator/generator.h"
#include "cp3/host/native_types.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "detail/class/class_model.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The streaming-parser handle marker sema publishes for `JSON.parser<T>`
// (src/std/json/sema.cpp). Receivers of this type lower `write`/`end`
// verbatim onto `::cp3::runtime::json::StreamParser` (the fs-stream
// precedent, src/std/fs/codegen.cpp).
constexpr const char* kJsonStreamParser = "$json:StreamParser";

/// The candidate a typo most likely meant: the documented member that shares
/// the longest prefix with the name (the fs stream suggestion rule).
std::string jsonStreamMemberSuggestion(
    const std::string& prop, const std::vector<std::string>& candidates) {
    std::string best;
    std::size_t bestLen = 0;
    for (const std::string& candidate : candidates) {
        std::size_t common = 0;
        while (common < prop.size() && common < candidate.size() &&
               prop[common] == candidate[common]) {
            ++common;
        }
        if (common > bestLen) {
            bestLen = common;
            best = candidate;
        }
    }
    return bestLen >= 2 ? best : std::string();
}

// One data field of a registered record shape: the cp3 side (name + type, for
// the sema shape label) and the C++ side (member spelling + the extraction the
// generated builder calls).
struct RecordField {
    std::string name;
    Type type;
    std::string cppType;
    std::string extract;
};

RecordField recordField(const std::string& name, Type type, std::string cppType,
                        std::string extract) {
    RecordField out;
    out.name = name;
    out.type = std::move(type);
    out.cppType = std::move(cppType);
    out.extract = std::move(extract);
    return out;
}

// v0.3.0: interface records whose fields may include nested interface fields
// (`recordFieldOf` emits extract = "nested:<InterfaceName>" for them). Filled
// by collectJsonShapes pass 1 (interface registration) and pass 2 (field
// lists); the builder for a "nested:" field recurses through the same map.
std::map<std::string, const InterfaceDeclaration*> gJsonInterfaceByName;
std::map<std::string, std::vector<RecordField>> gJsonInterfaceFields;

const InterfaceDeclaration* interfaceByName(const std::string& name) {
    const auto it = gJsonInterfaceByName.find(name);
    return it == gJsonInterfaceByName.end() ? nullptr : it->second;
}

// ---------------------------------------------------------------------------
// Inline object type arguments (`JSON.parse<{ x: number }>`)
//
// sema resolves the annotation to the `$o{...}` object shape (makeObjectType),
// so the plainness of the shape decides the C++ spelling of the struct the
// parse builds:
//   * a plain shape of primitives, one-level primitive arrays or nested
//     plain records: the value-shape machinery spells it (the same struct
//     object literals use, support/value_shapes.cpp);
//   * a shape with `?:` members (no value-shape spelling): the object
//     model's plain field struct spells it (objectStructsText skips it while
//     the value-shape path owns it, so exactly one path claims it).
// Either way the builder is the same `parseRecord` builder the interface
// path emits; nested plain records recurse with the same rules.
//
// Missing vs. extra keys follow the STDLIB spec (see the header comment):
// an extra key is ignored; a declared key whose field is optional
// (`?:`, `| undefined`, `T?` over a single payload) may be absent, in which
// case the field keeps its empty state (undefined); any other missing key
// throws `json::ParseError` (catchable). A mistyped key always throws.
//
// The same rules/builders back `JSON.parse<T>` and the file-oriented
// `JSON.parseFile(Sync)<T>` and `JSON.verify<T>` — the builder text is one
// shared function of the resolved record plan, so the four forms can never
// drift apart.
// ---------------------------------------------------------------------------

// One field of an inline record, resolved to its C++ extraction.
struct InlineField {
    std::string name;      // the JSON key (matched case-sensitively)
    Type inner;            // the payload type (a `T | undefined` field keeps T)
    std::string innerCpp;  // the payload's C++ spelling
    std::string memberCpp;  // the member's full spelling (wrapper included)
    bool optional = false;  // an absent key is `undefined`, not an error
    bool maybe = false;     // the member is `Maybe<...>` rather than `std::optional<...>`
    NullishKind nullKind = NullishKind::None;  // flavor of the empty state
};

// One inline record shape, resolved to its generated struct.
struct InlineRecordPlan {
    std::string structName;
    std::vector<InlineField> fields;
};

std::optional<InlineRecordPlan> planInlineRecord(const Type& t, int depth);

// The payload kinds a field may carry: a primitive, a one-level primitive
// array or a nested plain record. Resolving a nested record registers its
// struct (same as the top level), so no second representation is minted.
bool payloadInlineSupported(const Type& t, int depth) {
    switch (t.kind) {
        case TypeKind::F64:
        case TypeKind::String:
        case TypeKind::Boolean:
            return true;
        case TypeKind::Native:
            return isNativeType(t);
        case TypeKind::Array: {
            if (t.parts.size() != 1) return false;
            const TypeKind e = t.parts.front().kind;
            return e == TypeKind::F64 || e == TypeKind::String ||
                   e == TypeKind::Boolean || isNativeType(t.parts.front());
        }
        case TypeKind::Object:
            return planInlineRecord(t, depth + 1).has_value();
        default:
            return false;
    }
}

// Plans one field. `memberCpp` is the member's full spelling in the struct
// (the same string classify spells for it), so the generated wrapper around
// a present payload always matches the declaration. A union over one payload
// and a nullish member (`X | undefined`, `X | null`, `T?`) is an absent-
// allowed field; a union with more than one payload is not supported.
// `valueShapeSpelling` selects the member's inline-struct restrictions: the
// generated value-shape `cp3ToText()` can render a single-flavor primitive
// option, but no `Maybe<>` / object-valued optional (no overload exists),
// so those shapes fall to the object model instead.
bool planInlineField(const std::string& name, const std::string& memberCpp,
                     const Type& t, bool modifierOptional,
                     InlineField& out, int depth,
                     bool valueShapeSpelling) {
    Type inner = t;
    bool optional = modifierOptional;
    NullishKind flavor = NullishKind::None;
    if (t.isUnion() || t.isNullable()) {
        std::vector<Type> keep;
        for (const Type& part : t.parts) {
            if (!part.isNullish()) keep.push_back(part);
        }
        if (keep.size() != 1 || keep.front().isNullish()) return false;
        inner = keep.front();
        optional = true;
        flavor = nullishKindOf(t);
        if (valueShapeSpelling) {
            const bool primitive = inner.kind == TypeKind::F64 ||
                                   inner.kind == TypeKind::String ||
                                   inner.kind == TypeKind::Boolean;
            if (!primitive) return false;
            if (flavor == NullishKind::Mixed) return false;  // Maybe member
        }
    } else if (t.isNullish()) {
        return false;  // `undefined`/`null` alone carries no JSON value
    }
    // classify spells the two-flavor union as `cp3::runtime::Maybe<...>`
    // (no leading `::`), everything else empty-flavored as `std::optional<`.
    const bool maybe =
        memberCpp.rfind("cp3::runtime::Maybe<", 0) == 0 ||
        memberCpp.rfind("::cp3::runtime::Maybe<", 0) == 0;
    if (optional && !maybe && memberCpp.rfind("std::optional<", 0) != 0 &&
        memberCpp.rfind("::cp3::runtime::OptionalHandle<", 0) != 0 &&
        memberCpp.rfind("cp3::runtime::OptionalHandle<", 0) != 0) {
        // The struct's member would not carry the wrapper the builder assigns.
        return false;
    }
    if (!payloadInlineSupported(inner, depth)) return false;
    const CppInfo innerCpp = classify(inner);
    if (!innerCpp.representable) return false;
    out.name = name;
    out.inner = inner;
    out.innerCpp = innerCpp.cpp;
    out.memberCpp = memberCpp;
    out.optional = optional;
    out.maybe = maybe;
    out.nullKind = flavor;
    return true;
}

// Plans one inline record shape: the value-shape struct when every member
// carries a value-shape spelling, else the object model's plain field
// struct (which owns the `?:` shapes). False when any member has no JSON
// extraction (a method, a function field, an unspellable type).
std::optional<InlineRecordPlan> planInlineRecord(const Type& t, int depth) {
    if (t.kind != TypeKind::Object || depth > 32) return std::nullopt;
    std::string structName;
    std::vector<ObjectField> valueFields;
    if (objectShapeOf(t, structName, valueFields)) {
        std::vector<InlineField> fields;
        bool ok = true;
        for (const ObjectField& field : valueFields) {
            InlineField planned;
            if (!planInlineField(field.name, field.cpp, field.type,
                                 /*modifierOptional=*/false, planned,
                                 depth, /*valueShapeSpelling=*/true)) {
                ok = false;
                break;
            }
            fields.push_back(std::move(planned));
        }
        if (ok) return InlineRecordPlan{std::move(structName), std::move(fields)};
    }
    // The object model owns shapes the value-shape path cannot spell; its
    // plain field struct (emitted by objectStructsText) is the struct.
    const ObjectModel* om = ModelRegistry::get().objectByLabel(t.name);
    if (om == nullptr || om->isInterface) return std::nullopt;
    if (!ModelRegistry::get().objectUsable(t.name)) return std::nullopt;
    std::vector<InlineField> fields;
    for (const ObjectFieldModel& field : om->fields) {
        if (field.isMethod || field.isFunction) return std::nullopt;
        const std::string memberCpp = objectFieldCpp(field);
        if (memberCpp.empty()) return std::nullopt;
        InlineField planned;
        if (!planInlineField(field.name, memberCpp, field.type,
                             /*modifierOptional=*/field.optional, planned,
                             depth, /*valueShapeSpelling=*/false)) {
            return std::nullopt;
        }
        fields.push_back(std::move(planned));
    }
    return InlineRecordPlan{om->structName, std::move(fields)};
}

std::optional<std::string> emitInlineRecordBody(const InlineRecordPlan& plan,
                                                const std::string& target,
                                                const std::string& fvar,
                                                int depth, bool nativeNumeric);

// The wrapper around a present payload's value: the member's optional
// flavor decides between `std::optional`, `Maybe<>` and the counted-handle
// `OptionalHandle<>` its member spelling names.
std::string wrapPresent(const InlineField& field, const std::string& value) {
    if (field.maybe) {
        return "cp3::runtime::Maybe<" + field.innerCpp + ">(" + value + ")";
    }
    if (field.memberCpp.rfind("::cp3::runtime::OptionalHandle<", 0) == 0 ||
        field.memberCpp.rfind("cp3::runtime::OptionalHandle<", 0) == 0) {
        return "::cp3::runtime::OptionalHandle<" + field.innerCpp +
               ">(" + value + ")";
    }
    return "std::optional<" + field.innerCpp + ">(" + value + ")";
}

// The empty state a `null` fills for a null-flavored optional member.
std::string emptyPresent(const InlineField& field) {
    return field.maybe
               ? "cp3::runtime::Maybe<" + field.innerCpp + ">(nullptr)"
               : std::string("std::nullopt");
}

// v0.3.0 §3.7: the native numeric field rows. `f64`/`f32` are float slots (any
// decimal text the width holds); every integer row converts the exact decimal
// text (fraction -> SyntaxError, out of range -> RangeError). The names match
// the named wrappers in cp3/std/json_parse.hpp.
struct NativeJsonRow {
    const char* name;
    const char* cpp;
    const char* scalar;
    const char* array;
};

const NativeJsonRow kNativeJsonRows[] = {
    {"i8", "std::int8_t", "i8Field", "i8ArrayField"},
    {"i16", "std::int16_t", "i16Field", "i16ArrayField"},
    {"i32", "std::int32_t", "i32Field", "i32ArrayField"},
    {"i64", "std::int64_t", "i64Field", "i64ArrayField"},
    {"i128", "__int128", "i128Field", "i128ArrayField"},
    {"u8", "std::uint8_t", "u8Field", "u8ArrayField"},
    {"u16", "std::uint16_t", "u16Field", "u16ArrayField"},
    {"u32", "std::uint32_t", "u32Field", "u32ArrayField"},
    {"u64", "std::uint64_t", "u64Field", "u64ArrayField"},
    {"u128", "unsigned __int128", "u128Field", "u128ArrayField"},
    {"isize", "std::ptrdiff_t", "isizeField", "isizeArrayField"},
    {"usize", "std::size_t", "usizeField", "usizeArrayField"},
    {"f32", "float", "f32Field", "f32ArrayField"},
    {"f64", "double", "f64Field", "f64ArrayField"},
};

const NativeJsonRow* nativeJsonRow(const std::string& name) {
    for (const NativeJsonRow& row : kNativeJsonRows) {
        if (name == row.name) return &row;
    }
    return nullptr;
}

std::string nativeNumberReader(const Type& type, const std::string& verb) {
    const bool array = type.kind == TypeKind::Array && !type.parts.empty();
    const Type& element = array ? type.parts.front() : type;
    if (!element.isNumber() && !isNativeType(element)) return {};
    return verb + "NativeNumber" + (array ? "Array<" : "<") + classify(element).cpp + ">";
}

// The extraction call for an Object payload: `makeRef<S>` around the nested
// builder, wrapped in the member's optional flavor when one was passed.
// A required field reads through the enclosing Fields vector via recordField
// (`var`); a present optional field holds the value itself via recordValue.
std::string emitNestedRecord(const Type& nestedType, int fdepth,
                             const std::string& fvar, const std::string& name,
                             const InlineField* member, bool nativeNumeric) {
    const std::optional<InlineRecordPlan> nested =
        planInlineRecord(nestedType, fdepth + 1);
    if (!nested) return std::string();
    const std::string inner = "cp3_f" + std::to_string(fdepth);
    const std::optional<std::string> body =
        emitInlineRecordBody(*nested, "cp3_in", inner, fdepth + 1,
                             nativeNumeric);
    if (!body) return std::string();
    std::string read = "::cp3::runtime::json::";
    if (member) {
        read += "recordValue(*" + fvar + ", ";
    } else {
        read += "recordField(" + fvar + ", " + name + ", ";
    }
    read += "[](const ::cp3::runtime::json::Record& " + inner +
            ") { " + nested->structName + " cp3_in{}; " + *body +
            "return cp3_in; })";
    std::string call =
        "::cp3::runtime::makeRef<" + nested->structName + ">(" + read + ")";
    if (member) call = wrapPresent(*member, call);
    return call;
}

// The extraction for one field. `member` is its full `target.member` path.
// `nativeNumeric` is true in a native-mode package: a `number`-typed field is
// then the native `f64` slot, so it uses the range-checking float reader.
std::optional<std::string> emitInlineField(const InlineField& field,
                                           const std::string& member,
                                           const std::string& fvar,
                                           int depth, bool nativeNumeric) {
    const std::string name = cppStringLiteral(field.name);
    std::string out;
    // v0.3.0 §3.7: a native numeric field (i8..i128/u8..u128/isize/usize/f32)
    // uses the exact-width reader; `f64` resolves to the number type and is
    // handled by the Number cases below.
    const NativeJsonRow* nativeRow =
        field.inner.kind == TypeKind::Native ? nativeJsonRow(field.inner.name)
                                             : nullptr;
    if (nativeRow != nullptr && !field.optional) {
        return member + " = ::cp3::runtime::json::" +
               std::string(nativeRow->scalar) + "(" + fvar + ", " + name +
               "); ";
    }
    if (!field.optional) {
        // Required: the reader throws on a missing or mistyped key.
        switch (field.inner.kind) {
            case TypeKind::F64:
                return member + " = ::cp3::runtime::json::" +
                       (nativeNumeric ? "f64Field" : "numberField") + "(" +
                       fvar + ", " + name + "); ";
            case TypeKind::String:
                return member + " = ::cp3::runtime::json::stringField(" +
                       fvar + ", " + name + "); ";
            case TypeKind::Boolean:
                return member + " = ::cp3::runtime::json::boolField(" + fvar +
                       ", " + name + "); ";
            case TypeKind::Array: {
                const TypeKind e = field.inner.parts.front().kind;
                const std::string elementName = field.inner.parts.front().name;
                const NativeJsonRow* elementRow =
                    e == TypeKind::Native ? nativeJsonRow(elementName)
                                          : nullptr;
                std::string reader;
                if (elementRow != nullptr) {
                    reader = elementRow->array;
                } else if (e == TypeKind::F64) {
                    reader = nativeNumeric ? "f64ArrayField"
                                           : "numberArrayField";
                } else if (e == TypeKind::String) {
                    reader = "stringArrayField";
                } else {
                    reader = "boolArrayField";
                }
                std::string call = "::cp3::runtime::json::" + reader + "(" +
                                   fvar + ", " + name + ")";
                return member + " = " + call + "; ";
            }
            case TypeKind::Object: {
                const std::string call =
                    emitNestedRecord(field.inner, depth + 1, fvar, name,
                                     /*member=*/nullptr, nativeNumeric);
                if (call.empty()) return std::nullopt;
                return member + " = " + call + "; ";
            }
            default:
                return std::nullopt;
        }
    }
    // Optional: absent means `undefined`; present means the ordinary kind
    // check, and `null` is a mismatch unless the payload's flavor is null.
    const std::string var = "cp3_v" + std::to_string(depth);
    out += "if (const ::cp3::runtime::json::Value* " + var +
           " = ::cp3::runtime::json::findField(" + fvar + ", " + name +
           ")) { ";
    const bool jsonNull = field.nullKind == NullishKind::Null ||
                          field.nullKind == NullishKind::Mixed;
    if (jsonNull) {
        out += "if (" + var +
               "->kind == ::cp3::runtime::json::Value::Kind::Null) { ";
        out += member + " = " + emptyPresent(field) + "; } else { ";
    }
    // v0.3.0 §3.7: a present optional native numeric member converts through
    // the Value wrapper (which range-checks exactly).
    const std::string valueReader =
        nativeRow != nullptr
            ? std::string(nativeRow->name) + "Value"
            : (nativeNumeric && field.inner.kind == TypeKind::F64)
                  ? "f64Value"
                  : "";
    if (!valueReader.empty() && field.inner.kind != TypeKind::Object) {
        out += member + " = " +
               wrapPresent(field, "::cp3::runtime::json::" + valueReader +
                                      "(*" + var + ", " + name + ")") +
               "; ";
        if (jsonNull) out += "} ";
        out += "} ";
        return out;
    }
    switch (field.inner.kind) {
        case TypeKind::Array: {
            const Type& element = field.inner.parts.front();
            if (!nativeNumeric || (!element.isNumber() && !isNativeType(element))) {
                return std::nullopt;
            }
            const std::string call = "::cp3::runtime::json::nativeNumberArrayValue<" +
                classify(element).cpp + ">(*" + var + ", " + name + ")";
            out += member + " = " + wrapPresent(field, call) + "; ";
            break;
        }
        case TypeKind::F64:
            out += "::cp3::runtime::json::requireKind(*" + var +
                   ", ::cp3::runtime::json::Value::Kind::Number, "
                   "\"a number\"); ";
            out += member + " = " + wrapPresent(field, var + "->number") +
                   "; ";
            break;
        case TypeKind::String:
            out += "::cp3::runtime::json::requireKind(*" + var +
                   ", ::cp3::runtime::json::Value::Kind::String, "
                   "\"a string\"); ";
            out += member + " = " + wrapPresent(field, var + "->text") +
                   "; ";
            break;
        case TypeKind::Boolean:
            out += "::cp3::runtime::json::requireKind(*" + var +
                   ", ::cp3::runtime::json::Value::Kind::Bool, "
                   "\"a boolean\"); ";
            out += member + " = " + wrapPresent(field, var + "->boolean") +
                   "; ";
            break;
        case TypeKind::Object: {
            out += "::cp3::runtime::json::requireKind(*" + var +
                   ", ::cp3::runtime::json::Value::Kind::Object, "
                   "\"an object\"); ";
            const std::string call =
                emitNestedRecord(field.inner, depth + 1, var, name, &field,
                                 nativeNumeric);
            if (call.empty()) return std::nullopt;
            out += member + " = " + call + "; ";
            break;
        }
        default:
            return std::nullopt;
    }
    if (jsonNull) out += "} ";
    out += "} ";
    return out;
}

std::optional<std::string> emitInlineRecordBody(const InlineRecordPlan& plan,
                                                const std::string& target,
                                                const std::string& fvar,
                                                int depth, bool nativeNumeric) {
    std::string out;
    for (const InlineField& field : plan.fields) {
        const std::string member = target + "." + mapIdent(field.name);
        const std::optional<std::string> stmt =
            emitInlineField(field, member, fvar, depth, nativeNumeric);
        if (!stmt) return std::nullopt;
        out += *stmt;
    }
    return out;
}

// The whole `JSON.parse<{...}>(text)` expression for a resolved object
// shape. nullopt when the shape is not a plain record this lowering can
// build; the caller then keeps the unsupported-argument diagnostic. The
// struct is the value-shape/object-model struct the unit already spells,
// named here, so the globals/decls emission picks it up from the text.
// One inline record build: the struct spelling and the complete builder body
// (the `<name> cp3_out{}; ...; return cp3_out;` suffix the generated lambda
// spells verbatim). Interface-record builders carry the same shape, so every
// call site wraps it identically.
struct RecordBuild {
    std::string structName;
    std::string bodyEnd;
};

std::optional<RecordBuild> inlineRecordBuild(const Type& t,
                                             bool nativeNumeric) {
    const std::optional<InlineRecordPlan> plan = planInlineRecord(t, 0);
    if (!plan) return std::nullopt;
    const std::optional<std::string> body =
        emitInlineRecordBody(*plan, "cp3_out", "cp3_f", 0, nativeNumeric);
    if (!body) return std::nullopt;
    RecordBuild out;
    out.structName = plan->structName;
    out.bodyEnd = plan->structName + " cp3_out{}; " + *body + "return cp3_out;";
    return out;
}

// The `[](const Record& cp3_f) { ... }` suffix for a record build: the
// builder lambda that parses the fields into the plain field struct.
std::string recordBuilderLambdaText(const std::string& builderText) {
    return "[](const ::cp3::runtime::json::Record& cp3_f) { " + builderText +
           " }";
}

std::string recordBuilderLambda(const RecordBuild& build) {
    return recordBuilderLambdaText(build.bodyEnd);
}

std::optional<std::string> jsonInlineRecordParse(const Type& t,
                                                 const std::string& text,
                                                 bool nativeNumeric) {
    const std::optional<RecordBuild> build = inlineRecordBuild(t, nativeNumeric);
    if (!build) return std::nullopt;
    return "::cp3::runtime::makeRef<" + build->structName +
           ">(::cp3::runtime::json::parseRecord(" + text +
           ", " + recordBuilderLambda(*build) + "))";
}

// sema's type key (type_check.cpp: typeKey), replicated so a receiver's Object
// type can be matched back to the registered interface without a sema-side
// handshake.
std::string typeKey(const Type& t) {
    std::string out = typeKindName(t.kind);
    out += '|';
    out += t.name;
    out += '|';
    if (t.isLiteral()) {
        switch (t.literalBase) {
            case TypeKind::F64: out += std::to_string(t.numberValue); break;
            case TypeKind::String: out += t.stringValue; break;
            case TypeKind::Boolean: out += t.boolValue ? "T" : "F"; break;
            default: break;
        }
    }
    for (const Type& part : t.parts) {
        out += '<';
        out += typeKey(part);
        out += '>';
    }
    return out;
}

// The shape label sema's makeObjectType computes for a closed field list.
std::string shapeLabel(const std::vector<RecordField>& fields) {
    std::string out = "$o{";
    for (const RecordField& field : fields) {
        out += field.name;
        out += ':';
        out += typeKey(field.type);
        out += ',';
    }
    out += '}';
    return out;
}

std::string keyName(const Expr* key) {
    if (!key) return std::string();
    if (key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*key).name;
    }
    if (key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*key).value;
    }
    return std::string();
}

// A primitive field, or a one-level array of one: the only field shapes the
// generated builder reads. `container` is set on the array recursion.
std::optional<RecordField> recordFieldOf(const std::string& name,
                                         const TypeNode* tn, bool container,
                                         std::set<std::string>& inProgress);
std::optional<std::vector<RecordField>> recordFields(
    const InterfaceDeclaration& iface, std::set<std::string> inProgress = {});

std::optional<RecordField> recordFieldOf(const std::string& name,
                                         const TypeNode* tn, bool container,
                                         std::set<std::string>& inProgress) {
    if (!tn) return std::nullopt;
    if (tn->kind == NodeKind::ArrayType && !container) {
        const auto& at = static_cast<const ArrayType&>(*tn);
        return recordFieldOf(name, at.element.get(), true, inProgress);
    }
    if (tn->kind != NodeKind::NamedType) return std::nullopt;
    const std::string& typeName = static_cast<const NamedType&>(*tn).name;
    // v0.3.0: a field whose type is another registered interface ("nested:").
    // The nested interface must build (the recursion guard breaks cycles: a
    // cyclic shape is rejected as unsupported).
    if (const NativeJsonRow* row = nativeJsonRow(typeName)) {
        // v0.3.0 §3.7: a native numeric field keeps its exact-width reader.
        // `f64` resolves to the cp3 number type; the row name still selects
        // the float reader (the same double, plus the range check).
        const bool isFloat = typeName == "f32" || typeName == "f64";
        const Type element =
            isFloat && typeName == "f64"
                ? Type::f64()
                : Type::native(std::string(row->name));
        if (container) {
            return recordField(name, Type::array(element),
                               "::cp3::runtime::Array<" +
                                   std::string(row->cpp) + ">",
                               row->array);
        }
        return recordField(name, element, row->cpp, row->scalar);
    }
    if (typeName == "string") {
        return container ? recordField(name, Type::array(Type::string()),
                                       "::cp3::runtime::Array<std::string>",
                                       "stringArrayField")
                         : recordField(name, Type::string(), "std::string",
                                       "stringField");
    }
    if (typeName == "bool") {
        return container
                   ? recordField(name, Type::array(Type::boolean()),
                                 "::cp3::runtime::Array<bool>", "boolArrayField")
                   : recordField(name, Type::boolean(), "bool", "boolField");
    }
    if (!container) {
        if (const auto* nested = interfaceByName(typeName)) {
            if (const auto fields = recordFields(*nested, inProgress)) {
                return recordField(name, Type::named(TypeKind::Object, shapeLabel(*fields)),
                                   "cp3_iface_" + mapIdent(typeName), "nested:" + typeName);
            }
        }
    }
    return std::nullopt;
}

// Every declared data field, or nothing when the interface is not a plain
// record (a method, a computed key, an optional or a deeper field type).
std::optional<std::vector<RecordField>> recordFields(
    const InterfaceDeclaration& iface, std::set<std::string> inProgress) {
    if (!iface.typeParams.empty() || inProgress.count(iface.name) != 0) return std::nullopt;
    inProgress.insert(iface.name);
    std::vector<RecordField> fields;
    for (const auto& memberPtr : iface.members) {
        if (!memberPtr) continue;
        if (memberPtr->kind != NodeKind::PropertySignature) return std::nullopt;
        const auto& ps = static_cast<const PropertySignature&>(*memberPtr);
        const std::string name = keyName(ps.key.get());
        if (name.empty() || ps.computed || ps.optional) return std::nullopt;
        auto field =
            recordFieldOf(name, ps.type.get(), false, inProgress);
        if (!field) return std::nullopt;
        fields.push_back(std::move(*field));
    }
    return fields;
}

std::string structText(const std::string& name,
                       const std::vector<RecordField>& fields) {
    std::string out = "struct " + mapIdent(name) + " {";
    for (const RecordField& field : fields) {
        out += "\n    " + field.cppType + " " + mapIdent(field.name) + "{};";
    }
    out += "\n};";
    return out;
}

std::string builderText(const std::string& name,
                        const std::vector<RecordField>& fields,
                        const std::string& varName = "cp3_f") {
    std::string out = mapIdent(name) + " cp3_out{};";
    for (const RecordField& field : fields) {
        const std::string fieldName = mapIdent(field.name);
        const std::string key = cppStringLiteral(field.name);
        if (field.extract.rfind("nested:", 0) == 0) {
            // A nested interface field: run the nested interface's builder
            // through `recordField` (the nested struct is emitted by
            // collectJsonShapes' second pass).
            const std::string nested = field.extract.substr(7);
            const auto it = gJsonInterfaceFields.find(nested);
            if (it == gJsonInterfaceFields.end()) return std::string();
            out += " cp3_out." + fieldName + " = ::cp3::runtime::makeRef<" +
                   mapIdent(nested) + ">(::cp3::runtime::json::recordField(" + varName + ", " +
                   key + ", [](const ::cp3::runtime::json::Record& cp3_n) { " +
                   builderText(nested, it->second, "cp3_n") + " }));";
            continue;
        }
        out += " cp3_out." + fieldName + " = ::cp3::runtime::json::" +
               field.extract + "(" + varName + ", " + key + ");";
    }
    out += " return cp3_out;";
    return out;
}

// The dynamic JSON value expression for `text`, whose static type is `t`.
// `depth` uniquifies the temporaries of nested array loops. Returns false when
// the type has no spelling in the value tree (a class/interface handle, an
// `undefined`-flavored optional, a function, ...).
// Numeric D65 values (Shape::Native) classify exactly like cp3 `number`
// for every consumer that only distinguishes "a number" in JSON emission.
bool isJsonNumeric(Shape s) {
    return s == Shape::Number || s == Shape::Native;
}

bool jsonValueForType(const Type& t, const std::string& text, std::string& out,
                      int depth) {
    const CppInfo ci = classify(t);
    switch (ci.shape) {
        case Shape::Number:
        case Shape::Native:
        case Shape::String:
        case Shape::Bool:
            out = "::cp3::runtime::json::value(" + text + ")";
            return true;
        case Shape::Null:
            out = "::cp3::runtime::json::nullValue()";
            return true;
        case Shape::Object: {
            std::string structName;
            std::vector<ObjectField> fields;
            if (!objectShapeOf(t, structName, fields)) return false;
            std::vector<std::string> members;
            members.reserve(fields.size());
            for (const ObjectField& field : fields) {
                std::string value;
                if (!jsonValueForType(
                        field.type, "(" + text + ")->" + mapIdent(field.name),
                        value, depth)) {
                    return false;
                }
                members.push_back("{" + cppStringLiteral(field.name) + ", " +
                                  value + "}");
            }
            out = "::cp3::runtime::json::objectValue({" +
                  joinStrings(members, ", ") + "})";
            return true;
        }
        case Shape::Array: {
            if (t.kind != TypeKind::Array || t.parts.empty()) return false;
            const Type elem = t.parts.front();
            const CppInfo ec = classify(elem);
            // A primitive (or nested primitive) array already has a direct
            // `value(Array<E>)` conversion.
            if (isJsonNumeric(ec.shape) || ec.shape == Shape::String ||
                ec.shape == Shape::Bool || ec.shape == Shape::Array) {
                out = "::cp3::runtime::json::value(" + text + ")";
                return true;
            }
            const std::string suffix = std::to_string(depth);
            const std::string item = "cp3_e" + suffix;
            const std::string items = "cp3_items" + suffix;
            const std::string src = "cp3_src" + suffix;
            std::string converted;
            if (!jsonValueForType(elem, item, converted, depth + 1)) {
                return false;
            }
            // Bind the array handle to a name: `*(<Ref>)` in a range-for would
            // bind the loop to storage owned by a temporary Ref (dangling).
            out = "([&]{ std::vector<::cp3::runtime::json::Value> " + items +
                  "; const auto " + src + " = (" + text +
                  "); if (" + src + ") { " + items + ".reserve(" + src +
                  "->size()); for (const auto& " + item + " : *" + src +
                  ") " + items + ".push_back(" + converted + "); } return "
                  "::cp3::runtime::json::arrayValue(std::move(" + items +
                  ")); }())";
            return true;
        }
        case Shape::Union:
            // A primitive value union (`number | string | boolean`) is a
            // std::variant; each alternative has a `value` overload.
            out = "std::visit([](const auto& cp3_u) { return "
                  "::cp3::runtime::json::value(cp3_u); }, " + text + ")";
            return true;
        default:
            return false;
    }
}

}  // namespace

// -----------------------------------------------------------------------------
// Record shape registration (usage-based reification)
// -----------------------------------------------------------------------------

void Generator::collectJsonShapes(const Program& program) {
    std::vector<const InterfaceDeclaration*> interfaces;
    for (const auto& stmtPtr : program.body) {
        if (!stmtPtr) continue;
        const Stmt* stmt = stmtPtr.get();
        if (stmt->kind == NodeKind::ExportDeclaration) {
            stmt = static_cast<const ExportDeclaration&>(*stmt).declaration.get();
        }
        if (stmt && stmt->kind == NodeKind::InterfaceDeclaration) {
            interfaces.push_back(static_cast<const InterfaceDeclaration*>(stmt));
        }
    }
    // v0.3.0: pass 1 — register every interface by name so nested field types
    // resolve in pass 2.
    for (const InterfaceDeclaration* iface : interfaces) {
        if (iface && !iface->name.empty()) gJsonInterfaceByName[iface->name] = iface;
    }
    // v0.3.0: pass 2 — compute the field lists of every interface first so a
    // "nested:" builder can look up the nested interface's fields, then emit
    // the structs/builders in program order.
    for (const InterfaceDeclaration* iface : interfaces) {
        if (iface && !iface->name.empty()) {
            if (auto fields = recordFields(*iface)) {
                gJsonInterfaceFields[iface->name] = std::move(*fields);
            }
        }
    }
    const auto emit = [&](auto&& self, const std::string& name) -> void {
        if (jsonShapeStructs_.contains(name)) return;
        const auto found = gJsonInterfaceFields.find(name);
        if (found == gJsonInterfaceFields.end()) return;
        const auto& fields = found->second;
        for (const RecordField& field : fields) {
            if (field.extract.rfind("nested:", 0) == 0) self(self, field.extract.substr(7));
        }
        // The interface keeps its own record struct (jsonRecordParse): the
        // object value-shape path (support/value_shapes.cpp) must not claim the
        // same `$o{...}` label.
        const auto label = shapeLabel(fields);
        objectShapeExclude(label);
        jsonShapeByLabel_[label] = name;
        jsonShapeStructs_[name] = structText(name, fields);
        jsonShapeBuilders_[name] = builderText(name, fields);
        jsonShapeDecls_ += jsonShapeStructs_[name] + "\n";
        jsonShapeUsed_.insert(name);
        std::vector<std::string> names;
        for (const RecordField& field : fields) {
            names.push_back(field.name);
        }
        jsonShapeFields_[name] = std::move(names);
    };
    for (const InterfaceDeclaration* iface : interfaces) {
        if (iface && !iface->name.empty()) emit(emit, iface->name);
    }
}

void Generator::emitJsonInterface(const InterfaceDeclaration& i) {
    // An interface declaration is type-only and always emits nothing here: a
    // plain record shape is registered by collectJsonShapes and materialized on
    // the first `JSON.parse<T>` use (jsonRecordParse), a spec 15 interface is
    // emitted as its wrapper struct (emit/class_shape.cpp), and a generic
    // interface is reified per instantiation (support/type_map.cpp). An unused
    // interface has no C++ spelling at all, exactly like a type alias.
    (void)i;
}

std::string Generator::emitJsonMember(const MemberExpr& m) {
    if (!m.object || m.optional) return std::string();
    const Type receiver = effectiveType(*m.object);
    if (receiver.kind != TypeKind::Object) return std::string();
    const auto shape = jsonShapeByLabel_.find(receiver.name);
    if (shape == jsonShapeByLabel_.end()) return std::string();
    const auto fields = jsonShapeFields_.find(shape->second);
    if (fields == jsonShapeFields_.end()) return std::string();
    bool declared = false;
    for (const std::string& name : fields->second) {
        if (name == m.property) {
            declared = true;
            break;
        }
    }
    if (!declared) return std::string();
    needsJson_ = true;
    return expr(*m.object) + "." + mapIdent(m.property);
}

// -----------------------------------------------------------------------------
// Calls
// -----------------------------------------------------------------------------

std::string Generator::emitJsonCall(const CallExpr& c, const MemberExpr& m) {
    if (m.optional) return std::string();
    if (m.property == "stringify") {
        if (std::string out = emitJsonStringify(c); !out.empty()) return out;
        if (c.arguments.empty() || !c.arguments.front() ||
            c.arguments.front()->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: JSON.stringify expects a value argument");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: JSON.stringify cannot serialize this value; "
                "only primitives, arrays, and object values with statically "
                "known fields are supported");
        }
        return "0.0";
    }
    if (m.property == "parse") {
        if (std::string out = emitJsonParse(c); !out.empty()) return out;
        if (c.arguments.size() != 1 || !c.arguments.front() ||
            c.arguments.front()->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: JSON.parse expects one string argument");
        } else if (c.typeArgs.empty() || !c.typeArgs.front()) {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: untyped JSON.parse has no runtime "
                "representation; use JSON.parse<T>");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: JSON.parse<T> does not support this type "
                "argument; only primitives, primitive arrays, and plain "
                "interface records are supported");
        }
        return "0.0";
    }
    if (m.property == "parseFileSync" || m.property == "parseFile") {
        const bool sync = m.property == "parseFileSync";
        if (std::string out = emitJsonParseFile(c, sync); !out.empty()) {
            return out;
        }
        const char* name = sync ? "parseFileSync" : "parseFile";
        if (c.arguments.size() != 1 || !c.arguments.front() ||
            c.arguments.front()->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                std::string("arity mismatch: JSON.") + name +
                    " expects one string argument");
        } else if (c.typeArgs.empty() || !c.typeArgs.front()) {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                std::string("type mismatch: untyped JSON.") + name +
                    " has no runtime representation; use JSON." + name + "<T>");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                std::string("type mismatch: JSON.") + name +
                    "<T> does not support this type argument; only "
                    "primitives, primitive arrays, and plain interface "
                    "records are supported");
        }
        return "0.0";
    }
    if (m.property == "stringifyToFileSync" || m.property == "stringifyToFile") {
        const bool sync = m.property == "stringifyToFileSync";
        if (std::string out = emitJsonStringifyToFile(c, sync); !out.empty()) {
            return out;
        }
        const char* name = sync ? "stringifyToFileSync" : "stringifyToFile";
        if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1] ||
            c.arguments[0]->kind == NodeKind::SpreadElement ||
            c.arguments[1]->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                std::string("arity mismatch: JSON.") + name +
                    " expects a path and a value argument");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                std::string("type mismatch: JSON.") + name +
                    " cannot serialize this value; only primitives, arrays, "
                    "and object values with statically known fields are "
                    "supported");
        }
        return "0.0";
    }
    if (m.property == "verify") {
        if (std::string out = emitJsonVerify(c); !out.empty()) return out;
        if (c.arguments.size() != 1 || !c.arguments.front() ||
            c.arguments.front()->kind == NodeKind::SpreadElement) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: JSON.verify expects one string argument");
        } else if (c.typeArgs.empty() || !c.typeArgs.front()) {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: untyped JSON.verify has no runtime "
                "representation; use JSON.verify<T>");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: JSON.verify<T> does not support this type "
                "argument; only primitives, primitive arrays, and plain "
                "interface records are supported");
        }
        return "0.0";
    }
    if (m.property == "parser") {
        if (std::string out = emitJsonParser(c); !out.empty()) return out;
        bool badArgs = c.arguments.size() != 1 && c.arguments.size() != 2;
        for (const auto& arg : c.arguments) {
            if (!arg || arg->kind == NodeKind::SpreadElement) badArgs = true;
        }
        if (badArgs) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: JSON.parser expects a callback and an "
                "optional path argument");
        } else if (c.typeArgs.empty() || !c.typeArgs.front()) {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: untyped JSON.parser has no runtime "
                "representation; use JSON.parser<T>");
        } else {
            reportUnsupported(
                c, diagcode::kTypeMismatch,
                "type mismatch: JSON.parser<T> does not support this type "
                "argument or callback; only primitives, primitive arrays, "
                "and plain interface records are supported");
        }
        return "0.0";
    }
    return std::string();
}

// The legacy fast paths shared by `JSON.stringify(value)`'s no-replacer call
// and the file-oriented stringify forms (`JSON.stringifyToFile(Sync)`):
// scalars, primitive arrays, composite literals, the dynamic value tree.
// `indent` is the trailing `, N` suffix the value-tree spelling carries
// (`""` when absent). Returns the serialized-text expression, or "" when the
// value has no spelling.
std::string Generator::stringifyFastValue(const Expr& arg,
                                          const std::string& indent) {
    // Typed direct-append path (compact form only): a composite literal, or a
    // non-literal plain object/array shape, appends its fields straight into
    // one std::string (appendJsonValue/appendJsonString, cp3/std/json.hpp)
    // instead of building the dynamic Value tree and walking it with glaze.
    // Fail-closed: every leaf must be a scalar, a native-numeric row, a
    // primitive array, or a nested plain object shape (`objectShapeOf`);
    // anything else (unions/optionals, spreads, computed or method keys,
    // class/interface/tuple handles, a pretty indent) yields nullopt here
    // and the emission below runs exactly as before.
    const bool compact = indent.empty();
    // Statements appending the JSON text of `access` (static type `t`) to
    // `cp3_out`. A nullopt anywhere fails the whole attempt.
    auto directType = [&](auto&& self, const Type& t,
                          const std::string& access,
                          int depth) -> std::optional<std::string> {
        const std::string call =
            "::cp3::runtime::json::appendJsonValue(cp3_out, (" + access + ")); ";
        switch (t.kind) {
            case TypeKind::F64:
            case TypeKind::String:
            case TypeKind::Boolean:
            case TypeKind::Null:
                return call;
            case TypeKind::Literal:
                if (t.literalBase == TypeKind::F64 ||
                    t.literalBase == TypeKind::String ||
                    t.literalBase == TypeKind::Boolean) {
                    return call;
                }
                return std::nullopt;
            case TypeKind::Native:
                // Only the exact-width numeric rows have a leaf writer;
                // every other native handle falls back below.
                if (nativeJsonRow(t.name) == nullptr) return std::nullopt;
                return call;
            case TypeKind::Array: {
                if (t.parts.size() != 1) return std::nullopt;
                const std::string src = "cp3_src" + std::to_string(depth);
                const std::string ix = "cp3_i" + std::to_string(depth);
                const std::optional<std::string> elem = self(
                    self, t.parts.front(), "(*" + src + ")[" + ix + "]",
                    depth + 1);
                if (!elem) return std::nullopt;
                return "{ const auto " + src + " = (" + access +
                       "); cp3_out.push_back('['); if (" + src +
                       ") { for (std::size_t " + ix + " = 0; " + ix + " < " +
                       src + "->size(); ++" + ix +
                       ") { if (" + ix +
                       " != 0) cp3_out.push_back(','); " + *elem +
                       " } } cp3_out.push_back(']'); } ";
            }
            case TypeKind::Object: {
                std::string structName;
                std::vector<ObjectField> fields;
                if (!objectShapeOf(t, structName, fields)) {
                    return std::nullopt;
                }
                std::string out = "cp3_out.push_back('{'); ";
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    const ObjectField& field = fields[i];
                    const std::optional<std::string> value = self(
                        self, field.type,
                        "(" + access + ")->" + mapIdent(field.name),
                        depth + 1);
                    if (!value) return std::nullopt;
                    if (i != 0) out += "cp3_out.push_back(','); ";
                    out += "::cp3::runtime::json::appendJsonString(cp3_out, " +
                           cppStringLiteral(field.name) +
                           "); cp3_out.push_back(':'); " + *value;
                }
                out += "cp3_out.push_back('}'); ";
                return out;
            }
            default:
                return std::nullopt;
        }
    };
    // Statements appending the JSON text of the literal expression `e`. The
    // leaf set mirrors jsonValueText (scalars and arrays; a non-literal
    // object leaf keeps today's path), so a literal this accepts serialized
    // through the Value tree before with the same bytes.
    auto directExpr = [&](auto&& self, const Expr& e,
                          int depth) -> std::optional<std::string> {
        if (e.kind == NodeKind::ArrayLiteral) {
            const auto& lit = static_cast<const ArrayLiteral&>(e);
            std::string out = "cp3_out.push_back('['); ";
            for (std::size_t i = 0; i < lit.elements.size(); ++i) {
                const Expr* element = lit.elements[i].get();
                if (!element || element->kind == NodeKind::SpreadElement) {
                    return std::nullopt;
                }
                const std::optional<std::string> sub =
                    self(self, *element, depth + 1);
                if (!sub) return std::nullopt;
                if (i != 0) out += "cp3_out.push_back(','); ";
                out += *sub;
            }
            out += "cp3_out.push_back(']'); ";
            return out;
        }
        if (e.kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(e);
            std::string out = "cp3_out.push_back('{'); ";
            for (std::size_t i = 0; i < lit.properties.size(); ++i) {
                const ObjectProperty* property = lit.properties[i].get();
                if (!property || property->computed || property->isMethod) {
                    return std::nullopt;
                }
                const std::string key = keyName(property->key.get());
                const Expr* value =
                    property->value
                        ? property->value.get()
                        : (property->shorthand ? property->key.get() : nullptr);
                if (key.empty() || !value ||
                    value->kind == NodeKind::SpreadElement) {
                    return std::nullopt;
                }
                const std::optional<std::string> sub =
                    self(self, *value, depth + 1);
                if (!sub) return std::nullopt;
                if (i != 0) out += "cp3_out.push_back(','); ";
                out += "::cp3::runtime::json::appendJsonString(cp3_out, " +
                       cppStringLiteral(key) +
                       "); cp3_out.push_back(':'); " + *sub;
            }
            out += "cp3_out.push_back('}'); ";
            return out;
        }
        const Type leafType = effectiveType(e);
        if (leafType.kind == TypeKind::Object) return std::nullopt;
        return directType(directType, leafType, expr(e), depth);
    };
    const auto directWrap = [](const std::string& stmts) {
        return "([&]{ std::string cp3_out; " + stmts +
               "return cp3_out; }())";
    };
    // A composite literal appends directly; on any shape it cannot prove,
    // it keeps the dynamic value tree below.
    if (compact && (arg.kind == NodeKind::ArrayLiteral ||
                    arg.kind == NodeKind::ObjectLiteral)) {
        if (const std::optional<std::string> stmts =
                directExpr(directExpr, arg, 0)) {
            needsJson_ = true;
            return directWrap(*stmts);
        }
    }
    // A composite literal serializes through the dynamic value tree.
    if (arg.kind == NodeKind::ArrayLiteral ||
        arg.kind == NodeKind::ObjectLiteral) {
        const std::string built = jsonValueText(arg);
        if (built.empty()) return std::string();
        needsJson_ = true;
        return "::cp3::runtime::json::stringify(" + built + indent + ")";
    }
    const Type argType = effectiveType(arg);
    const Shape shape = info(arg).shape;
    if (isJsonNumeric(shape) || shape == Shape::String ||
        shape == Shape::Bool || shape == Shape::Null) {
        needsJson_ = true;
        return "::cp3::runtime::json::stringify(" + expr(arg) + ")";
    }
    // A primitive (or nested primitive) array keeps the direct Array<E>
    // overload; every other array goes through the value tree.
    if (shape == Shape::Array && argType.kind == TypeKind::Array &&
        !argType.parts.empty()) {
        const CppInfo elem = classify(argType.parts.front());
        if (isJsonNumeric(elem.shape) || elem.shape == Shape::String ||
            elem.shape == Shape::Bool || elem.shape == Shape::Array) {
            needsJson_ = true;
            return "::cp3::runtime::json::stringify(" + expr(arg) + ")";
        }
    }
    // A non-literal plain object/array shape (the jsonValueForType set
    // below, minus unions) appends directly under one binding, so the
    // argument still evaluates exactly once.
    if (compact) {
        if (const std::optional<std::string> stmts =
                directType(directType, argType, "cp3_json_v", 0)) {
            needsJson_ = true;
            return "([&]{ const auto& cp3_json_v = (" + expr(arg) +
                   "); std::string cp3_out; " + *stmts +
                   "return cp3_out; }())";
        }
    }
    std::string value;
    if (jsonValueForType(argType, "cp3_json_v", value, 0)) {
        needsJson_ = true;
        return "([&]{ const auto& cp3_json_v = (" + expr(arg) +
               "); return ::cp3::runtime::json::stringify(" + value +
               indent + "); }())";
    }
    return std::string();
}

std::string Generator::emitJsonStringify(const CallExpr& c) {
    if (c.arguments.empty() || !c.arguments.front()) return std::string();
    const Expr* arg = c.arguments.front().get();
    if (arg->kind == NodeKind::SpreadElement) return std::string();
    for (std::size_t i = 1; i < c.arguments.size(); ++i) {
        const Expr* opt = c.arguments[i].get();
        if (!opt || opt->kind == NodeKind::SpreadElement) return std::string();
    }
    if (c.arguments.size() > 3) return std::string();
    // The second-argument classification: the legacy indent is a number; the
    // ECMAScript replacer is a function, an allowlist array, or nullish.
    // A string in the second slot is read as the `space` gap (a string is
    // not a valid replacer anyway; ECMAScript would ignore it).
    enum class Second { None, Indent, Space, Nullish, Replacer, Allowlist };
    Second second = Second::None;
    if (c.arguments.size() >= 2) {
        const Expr* secondArg = c.arguments[1].get();
        const Shape shape = info(*secondArg).shape;
        const Type type = effectiveType(*secondArg);
        if (secondArg->kind == NodeKind::NullLiteral ||
            secondArg->kind == NodeKind::UndefinedLiteral) {
            second = Second::Nullish;  // nullish replacer = no replacer
        } else if (isJsonNumeric(shape)) {
            second = Second::Indent;
        } else if (shape == Shape::String) {
            second = Second::Space;
        } else if (secondArg->kind == NodeKind::ArrayLiteral ||
                   secondArg->kind == NodeKind::ArrowFunction ||
                   type.kind == TypeKind::Function ||
                   (type.kind == TypeKind::Array && !type.parts.empty())) {
            second = (secondArg->kind == NodeKind::ArrayLiteral ||
                      (type.kind == TypeKind::Array && !type.parts.empty() &&
                       type.parts.front().kind == TypeKind::String))
                         ? Second::Allowlist
                         : Second::Replacer;
        } else {
            return std::string();
        }
        if (c.arguments.size() >= 3 && second == Second::Indent) {
            return std::string();  // indent and space are mutually exclusive
        }
        if (c.arguments.size() >= 3 && second == Second::Allowlist &&
            c.arguments[1].get()->kind == NodeKind::ArrayLiteral) {
            // An allowlist never takes a callback; `space` is arg 3 by the
            // same rule as the callback form, so only the nullish/space
            // shapes reach the allowlist path below.
            if (const Expr* third = c.arguments[2].get()) {
                const Shape thirdShape = info(*third).shape;
                if (!isJsonNumeric(thirdShape) && thirdShape != Shape::String) {
                    return std::string();
                }
            }
        }
    }
    // No replacer and no space: the legacy fast paths (scalars, primitive
    // arrays, literal composites, indent). A nullish replacer with a third
    // argument still carries a `space`, so it takes the gap path below.
    if (second == Second::None ||
        (second == Second::Indent) ||
        (second == Second::Nullish && c.arguments.size() < 3)) {
        // The optional indent argument applies to every form that lowers
        // through the dynamic value tree (`stringify(Value, int)`).
        std::string indent;
        if (second == Second::Indent) {
            indent = ", static_cast<int>(" + expr(*c.arguments[1]) + ")";
        }
        return stringifyFastValue(*arg, indent);
    }
    // The replacer/space path: always through the dynamic value tree.
    std::string gap = "std::string()";
    if (second == Second::Space) {
        gap = "::cp3::runtime::json::normalizeSpace(" + expr(*c.arguments[1]) + ")";
    } else if (c.arguments.size() >= 3) {
        const Expr* third = c.arguments[2].get();
        const Shape shape = info(*third).shape;
        if (!isJsonNumeric(shape) && shape != Shape::String) {
            return std::string();
        }
        gap = "::cp3::runtime::json::normalizeSpace(" + expr(*third) + ")";
    }
    // The `Value` the replacer walks.
    std::string valueExpr;
    if (arg->kind == NodeKind::ArrayLiteral ||
        arg->kind == NodeKind::ObjectLiteral) {
        const std::string built = jsonValueText(*arg);
        if (built.empty()) return std::string();
        valueExpr = built;
    } else {
        std::string converted;
        if (!jsonValueForType(effectiveType(*arg), "cp3_json_v", converted, 0)) {
            return std::string();
        }
        valueExpr = "([&]{ const auto& cp3_json_v = (" + expr(*arg) +
                    "); return " + converted + "; }())";
    }
    // The replacer text (`Replacer` or allowlist vector).
    std::string replacerExpr;
    if (second == Second::Allowlist) {
        if (c.arguments[1].get()->kind == NodeKind::ArrayLiteral) {
            const auto& lit =
                static_cast<const ArrayLiteral&>(*c.arguments[1]);
            std::vector<std::string> items;
            for (const auto& elementPtr : lit.elements) {
                const Expr* element = elementPtr.get();
                if (!element ||
                    element->kind == NodeKind::SpreadElement) {
                    return std::string();
                }
                if (element->kind == NodeKind::StringLiteral) {
                    items.push_back(cppStringLiteral(
                        static_cast<const StringLiteral&>(*element).value));
                } else {
                    return std::string();
                }
            }
            replacerExpr = "std::vector<std::string>{" +
                           joinStrings(items, ", ") + "}";
        } else {
            replacerExpr = "*(" + expr(*c.arguments[1]) + ")";
        }
    } else if (second == Second::Replacer) {
        const Expr* replacerArg = c.arguments[1].get();
        std::string callback;
        if (replacerArg->kind == NodeKind::ArrowFunction) {
            const auto& arrow = static_cast<const ArrowFunction&>(*replacerArg);
            // The C++ spelling of the two replacer parameters: the key is a
            // string, the value is the dynamic JSON tree. An annotation of
            // `unknown` (the placeholder) falls back to the context type.
            callback = emitArrow(arrow, {"std::string",
                                         "::cp3::runtime::json::Value"});
            std::size_t takes = arrow.params.size();
            std::string call = "cp3_fn";
            if (takes >= 2) {
                call += "(cp3_key, cp3_old)";
            } else if (takes == 1) {
                call += "(cp3_key)";
            } else {
                call += "()";
            }
            replacerExpr =
                "([&]{ auto cp3_fn = " + callback +
                "; return ::cp3::runtime::json::Replacer("
                "[cp3_fn](const std::string& cp3_key, "
                "const ::cp3::runtime::json::Value& cp3_old) -> "
                "std::optional<::cp3::runtime::json::Value> { return "
                "::cp3::runtime::json::toOptionalValue("
                "::cp3::runtime::json::value(" +
                call + ")); }); }())";
        } else {
            // A named function / function-typed value: it must accept the two
            // replacer arguments (key, value).
            replacerExpr =
                "([&]{ auto cp3_fn = (" + expr(*replacerArg) +
                "); return ::cp3::runtime::json::Replacer("
                "[cp3_fn](const std::string& cp3_key, "
                "const ::cp3::runtime::json::Value& cp3_old) -> "
                "std::optional<::cp3::runtime::json::Value> { return "
                "::cp3::runtime::json::toOptionalValue("
                "::cp3::runtime::json::value(cp3_fn(cp3_key, cp3_old))); }); "
                "}())";
        }
    }
    needsJson_ = true;
    if (second == Second::Space || second == Second::Nullish) {
        return "::cp3::runtime::json::stringify(" + valueExpr + ", " + gap +
               ")";
    }
    return "::cp3::runtime::json::stringify(" + valueExpr + ", " + replacerExpr +
           ", " + gap + ")";
}

std::string Generator::jsonValueText(const Expr& e) {
    // A composite literal recurses; the dynamic tree carries any nesting.
    if (e.kind == NodeKind::ArrayLiteral) {
        const auto& lit = static_cast<const ArrayLiteral&>(e);
        std::vector<std::string> items;
        for (const auto& elementPtr : lit.elements) {
            const Expr* element = elementPtr.get();
            if (!element || element->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            std::string text = jsonValueText(*element);
            if (text.empty()) return std::string();
            items.push_back(std::move(text));
        }
        return "::cp3::runtime::json::arrayValue({" + joinStrings(items, ", ") +
               "})";
    }
    if (e.kind == NodeKind::ObjectLiteral) {
        const auto& lit = static_cast<const ObjectLiteral&>(e);
        std::vector<std::string> members;
        for (const auto& propertyPtr : lit.properties) {
            const ObjectProperty* property = propertyPtr.get();
            if (!property || property->computed || property->isMethod) {
                return std::string();
            }
            const std::string key = keyName(property->key.get());
            const Expr* value =
                property->value
                    ? property->value.get()
                    : (property->shorthand ? property->key.get() : nullptr);
            if (key.empty() || !value || value->kind == NodeKind::SpreadElement) {
                return std::string();
            }
            std::string text = jsonValueText(*value);
            if (text.empty()) return std::string();
            members.push_back("{" + cppStringLiteral(key) + ", " + text + "}");
        }
        return "::cp3::runtime::json::objectValue({" + joinStrings(members, ", ") +
               "})";
    }
    // A scalar literal or a non-literal leaf: the runtime conversion overloads
    // (double, string, boolean, null, Array<E>).
    if (e.kind == NodeKind::NumberLiteral || e.kind == NodeKind::StringLiteral ||
        e.kind == NodeKind::BoolLiteral || e.kind == NodeKind::NullLiteral) {
        return "::cp3::runtime::json::value(" + expr(e) + ")";
    }
    const Shape shape = info(e).shape;
    if (!isJsonNumeric(shape) && shape != Shape::String && shape != Shape::Bool &&
        shape != Shape::Null && shape != Shape::Array) {
        return std::string();
    }
    return "::cp3::runtime::json::value(" + expr(e) + ")";
}

std::string Generator::emitJsonParse(const CallExpr& c) {
    if (c.arguments.size() != 1 || !c.arguments.front() || c.typeArgs.empty() ||
        !c.typeArgs.front()) {
        return std::string();
    }
    const Expr& textArg = *c.arguments.front();
    if (textArg.kind == NodeKind::SpreadElement) return std::string();
    return parseExprForTypeNode(*c.typeArgs.front(), expr(textArg), nullptr);
}

std::string Generator::parseExprForTypeNode(const TypeNode& tn,
                                            const std::string& textCppExpr,
                                            std::string* resultCppType) {
    // On success, spell `T` for a caller that needs the value's C++ type
    // (the streaming parser's handler); left untouched on failure.
    const auto finish = [this, &tn, resultCppType](
                            const std::string& out) -> std::string {
        if (out.empty() || resultCppType == nullptr) return out;
        std::optional<Type> canonical;
        if (const Type* published = sema_.typeOf(tn.nodeId);
            published && !published->isError() && !published->isUnknown()) {
            canonical = *published;
        }
        if (!canonical) canonical = typeFromTypeNode(tn);
        std::optional<std::string> cpp;
        if (canonical) {
            const CppInfo ci = classify(*canonical);
            if (ci.representable && !ci.cpp.empty()) cpp = ci.cpp;
        }
        if (!cpp && tn.kind == NodeKind::NamedType) {
            // A registered interface record: its wrapper spelling (the parse
            // expression yields `Ref<plain>`, which the wrapper converts from).
            const std::string& name = static_cast<const NamedType&>(tn).name;
            if (jsonShapeStructs_.count(name) != 0) {
                cpp = "cp3_iface_" + mapIdent(name);
            }
        }
        if (!cpp) return std::string();
        *resultCppType = *cpp;
        return out;
    };
    const std::string& text = textCppExpr;
    // An interface T is a reified record shape (collectJsonShapes).
    if (tn.kind == NodeKind::NamedType) {
        const std::string& name = static_cast<const NamedType&>(tn).name;
        if (jsonShapeStructs_.count(name) != 0) {
            return finish(jsonRecordParse(name, text));
        }
    }
    // An inline object annotation (`JSON.parse<{ x: number }>`): sema resolved
    // it to the `$o{...}` object shape. A plain record of primitives (and
    // nested plain records) lowers through the generated record builder;
    // anything else keeps the unsupported-argument diagnostic below (the
    // interface path above is untouched by this branch).
    std::optional<Type> objType;
    if (tn.kind == NodeKind::ObjectType) {
        if (std::optional<Type> mapped = typeFromTypeNode(tn);
            mapped && mapped->kind == TypeKind::Object) {
            objType = *mapped;
        }
    }
    if (!objType) {
        if (const Type* published = sema_.typeOf(tn.nodeId);
            published && published->kind == TypeKind::Object &&
            !published->isError()) {
            objType = *published;
        }
    }
    if (objType) {
        if (std::optional<std::string> out =
                jsonInlineRecordParse(*objType, text,
                                      true)) {
            needsJson_ = true;
            return finish(*out);
        }
        return std::string();  // an unsupported object shape: CP3401
    }
    const std::optional<Type> mapped = typeFromTypeNode(tn);
    if (!mapped) return std::string();
    const auto call = [this, &text](const std::string& reader) {
        needsJson_ = true;
        return "::cp3::runtime::json::" + reader + "(" + text + ")";
    };
    if (const auto reader = nativeNumberReader(*mapped, "parse"); !reader.empty()) return finish(call(reader));
    if (mapped->kind == TypeKind::F64) return finish(call("parseNumber"));
    if (mapped->kind == TypeKind::String) return finish(call("parseString"));
    if (mapped->kind == TypeKind::Boolean) return finish(call("parseBoolean"));
    if (mapped->kind != TypeKind::Array || mapped->parts.empty()) {
        return std::string();
    }
    const TypeKind element = mapped->parts.front().kind;
    if (element == TypeKind::F64) return finish(call("parseArray<double>"));
    if (element == TypeKind::String) return finish(call("parseArray<std::string>"));
    if (element == TypeKind::Boolean) return finish(call("parseArray<bool>"));
    return std::string();
}

// `JSON.parser<T>([path,] onValue)`: the streaming-parser factory. Each
// delivered slice is parsed with the exact `parse<T>` expression above over
// the handler's text parameter - except that a record T spells
// `parseRecordPrevalidated` instead of `parseRecord`: the scanner has
// already validated the slice (structure, duplicate keys), so the engine's
// `validateDocument` walk is redundant (see parseJsonObjectPrevalidated in
// cp3/std/json_parse.hpp). Primitive/array T keep the exact expression.
// The parsed value is handed to the callback (the stringify-replacer
// wrapper shape: the callback is bound to
// `cp3_fn` once, then called by the stored handler). A zero-parameter arrow
// still parses (validation runs) but calls `cp3_fn()`; more than one
// parameter has no spelling. `needsEventLoop_`/`needsFs_` stay clear: the
// scanner is synchronous and its text arrives through `write`.
std::string Generator::emitJsonParser(const CallExpr& c) {
    if (c.arguments.size() != 1 && c.arguments.size() != 2) {
        return std::string();
    }
    for (const auto& arg : c.arguments) {
        if (!arg || arg->kind == NodeKind::SpreadElement) return std::string();
    }
    if (c.typeArgs.empty() || !c.typeArgs.front()) return std::string();
    const TypeNode& tn = *c.typeArgs.front();
    const Expr& callbackArg = *c.arguments.back();
    const ArrowFunction* arrow = nullptr;
    if (callbackArg.kind == NodeKind::ArrowFunction) {
        arrow = &static_cast<const ArrowFunction&>(callbackArg);
        if (arrow->params.size() > 1) return std::string();
    }
    const std::string path = c.arguments.size() == 2
                                 ? expr(*c.arguments.front())
                                 : cppStringLiteral("$");
    std::string resultCppType;
    std::string parseExpr =
        parseExprForTypeNode(tn, "cp3_raw", &resultCppType);
    if (parseExpr.empty() || resultCppType.empty()) return std::string();
    // Record T only: swap the one `parseRecord(` spelling the record
    // emitters above produce (`jsonRecordParse` / `jsonInlineRecordParse`)
    // for its pre-validated sibling. Primitive/array expressions never spell
    // `parseRecord(`, so they are untouched; if the spelling ever changes
    // this is a no-op and the slice takes the ordinary `parseRecord` path.
    {
        const std::string needle = "::cp3::runtime::json::parseRecord(";
        if (const std::size_t at = parseExpr.find(needle);
            at != std::string::npos) {
            parseExpr.replace(at, needle.size(),
                              "::cp3::runtime::json::parseRecordPrevalidated(");
        }
    }
    // The cp3 type of `T` (sema-published, else the annotation's), for the
    // lexical declaration the arrow body reads its parameter through.
    std::optional<Type> valueType;
    if (const Type* published = sema_.typeOf(tn.nodeId);
        published && !published->isError() && !published->isUnknown()) {
        valueType = *published;
    }
    if (!valueType) valueType = typeFromTypeNode(tn);
    std::string callback;
    std::string callArgs = "cp3_v";
    if (arrow != nullptr) {
        if (arrow->params.empty()) callArgs.clear();
        // Type the lambda's parameter name for the body emission (the fs
        // listener precedent): sema types it contextually as `T`, but a
        // placeholder annotation would leave it undeclared in arrow.cpp's
        // scope, and member reads in the body (`row.id`) need the binding.
        pushScope();
        const Parameter* p =
            arrow->params.empty() ? nullptr : arrow->params.front().get();
        if (p && p->name && p->name->kind == NodeKind::Identifier &&
            valueType && !valueType->isUnknown() && !valueType->isError() &&
            !(valueType->kind == TypeKind::Object &&
              valueType->name == "$ambient")) {
            declare(static_cast<const Identifier&>(*p->name).name, *valueType);
        }
        callback = emitArrow(*arrow, {resultCppType});
        popScope();
    } else {
        // A named function / function-typed value: called with the one value
        // (the replacer precedent).
        callback = "(" + expr(callbackArg) + ")";
    }
    needsJson_ = true;
    return "([&]{ auto cp3_fn = " + callback +
           "; return ::cp3::runtime::json::StreamParser(" + path +
           ", [cp3_fn](const std::string& cp3_raw) mutable { " + resultCppType +
           " cp3_v = " + parseExpr + "; cp3_fn(" + callArgs + "); }); }())";
}

bool Generator::isJsonStreamReceiver(const Expr* e) const {
    if (e == nullptr) return false;
    return effectiveType(*e).name == kJsonStreamParser;
}

// The streaming handle's member calls (the fs-stream precedent): `write`
// forwards its arguments verbatim (the runtime gains the string and Buffer
// overloads; C++ overload resolution picks, and a wrong count or type is a
// C++ compile error exactly like `fs`'s write stream), `end` takes none,
// and anything else is a member-not-found error (CP3305) with the
// documented members as candidates.
std::string Generator::emitJsonStreamMemberCall(const CallExpr& c,
                                                const MemberExpr& m) {
    if (m.object == nullptr) return std::string();
    needsJson_ = true;
    if (m.property == "write") {
        return "(" + expr(*m.object) + ").write(" +
               joinStrings(emitPlainArgs(c), ", ") + ")";
    }
    if (m.property == "end" && c.arguments.empty()) {
        return "(" + expr(*m.object) + ").end()";
    }
    const std::vector<std::string> candidates = {"write", "end"};
    std::string message = "'StreamParser' has no member '" + m.property + "'";
    const std::string suggestion =
        jsonStreamMemberSuggestion(m.property, candidates);
    if (!suggestion.empty()) message += "; did you mean '" + suggestion + "'?";
    reportCodegenError(c, diagcode::kMemberNotFound, message);
    return "0.0";
}

std::string Generator::jsonRecordParse(const std::string& shape,
                                       const std::string& text) {
    needsJson_ = true;
    // The structs are emitted by collectJsonShapes pass 3 (jsonShapeDecls_);
    // only the first parse marks the shape used.
    jsonShapeUsed_.insert(shape);
    // A registered record is a plain object (spec 10): the parse builds the
    // field struct and the reference model wraps it, so the value converts to
    // the interface wrapper (`cp3_iface_<T>`) and reads through the handle.
    return "::cp3::runtime::makeRef<" + mapIdent(shape) +
           ">(::cp3::runtime::json::parseRecord(" + text +
           ", [](const ::cp3::runtime::json::Record& cp3_f) { " +
           jsonShapeBuilders_[shape] + " }))";
}

// The record build shared by the parse-file family and `verify<T>`: the
// registered interface's own struct text and builder body, else the inline
// object shape's shared plan. Returns the construction pieces, or nullopt
// when `T` denotes no record this unit can lower (the call site then keeps
// the unsupported-argument diagnostic).
std::optional<std::pair<std::string, std::string>>
Generator::jsonRecordBuildFor(const TypeNode& tn) {
    if (tn.kind == NodeKind::NamedType) {
        const std::string& name = static_cast<const NamedType&>(tn).name;
            if (jsonShapeStructs_.count(name) != 0 && jsonShapeBuilders_.count(name) != 0) {
            // Structs come from collectJsonShapes pass 3; only mark the shape used.
            jsonShapeUsed_.insert(name);
            return std::make_pair(mapIdent(name), jsonShapeBuilders_[name]);
        }
    }
    std::optional<Type> objType;
    if (tn.kind == NodeKind::ObjectType) {
        if (std::optional<Type> mapped = typeFromTypeNode(tn);
            mapped && mapped->kind == TypeKind::Object) {
            objType = *mapped;
        }
    }
    if (!objType) {
        if (const Type* published = sema_.typeOf(tn.nodeId);
            published && published->kind == TypeKind::Object &&
            !published->isError()) {
            objType = *published;
        }
    }
    if (!objType) return std::nullopt;
    if (std::optional<RecordBuild> build =
            inlineRecordBuild(*objType,
                              true)) {
        return std::make_pair(std::move(build->structName),
                              std::move(build->bodyEnd));
    }
    return std::nullopt;
}

// JSON.parseFile(Sync)<T>(path). The builder for a primitive T is the direct
// reader (parseFileSync's read is `readFileText`-wrapped into `json::ParseError`);
// the record forms share the parseRecord builder with verify<T>.
std::string Generator::emitJsonParseFile(const CallExpr& c, bool sync) {
    if (c.arguments.size() != 1 || !c.arguments.front() || c.typeArgs.empty() ||
        !c.typeArgs.front()) {
        return std::string();
    }
    const Expr& pathArg = *c.arguments.front();
    if (pathArg.kind == NodeKind::SpreadElement) return std::string();
    const std::string helper = sync ? "parseFileSync" : "parseFile";
    const std::string path = expr(pathArg);
    const TypeNode& tn = *c.typeArgs.front();
    needsFs_ = true;
    needsJsonFile_ = true;
    if (!sync) needsEventLoop_ = true;
    // Record T (a registered interface, or an inline object shape).
    if (std::optional<std::pair<std::string, std::string>> record =
            jsonRecordBuildFor(tn)) {
        needsJson_ = true;
        return "::cp3::runtime::json::" + helper + "(" + path +
               ", [](const std::string& cp3_t) { return "
               "::cp3::runtime::makeRef<" + record->first +
               ">(::cp3::runtime::json::parseRecord(cp3_t, " +
               recordBuilderLambdaText(record->second) + ")); })";
    }
    // Primitive / primitive-array T.
    const std::optional<Type> mapped = typeFromTypeNode(tn);
    if (!mapped) return std::string();
    needsJson_ = true;
    const auto callSync = [this, &path](const std::string& reader) {
        return "::cp3::runtime::json::" + reader +
               "(::cp3::runtime::json::readFileText(" + path + "))";
    };
    const auto callAsync = [this, &path, &helper](const std::string& reader) {
        return "::cp3::runtime::json::" + helper + "(" + path +
               ", [](const std::string& cp3_t) { return "
               "::cp3::runtime::json::" + reader + "(cp3_t); })";
    };
    const auto emitReader = [sync, &callSync, &callAsync](const std::string& reader) {
        return sync ? callSync(reader) : callAsync(reader);
    };
    if (const auto reader = nativeNumberReader(*mapped, "parse"); !reader.empty()) return emitReader(reader);
    if (mapped->kind == TypeKind::F64) return emitReader("parseNumber");
    if (mapped->kind == TypeKind::String) return emitReader("parseString");
    if (mapped->kind == TypeKind::Boolean) return emitReader("parseBoolean");
    if (mapped->kind != TypeKind::Array || mapped->parts.empty()) {
        return std::string();
    }
    const TypeKind element = mapped->parts.front().kind;
    if (element == TypeKind::F64) return emitReader("parseArray<double>");
    if (element == TypeKind::String) return emitReader("parseArray<std::string>");
    if (element == TypeKind::Boolean) return emitReader("parseArray<bool>");
    return std::string();
}

// JSON.verify<T>(text). The record forms tunnel the parse<T> checker into
// `verifyRecord` (`false` instead of a throw); the primitive forms call the
// matching `verify*` readers. Never throws.
std::string Generator::emitJsonVerify(const CallExpr& c) {
    if (c.arguments.size() != 1 || !c.arguments.front() || c.typeArgs.empty() ||
        !c.typeArgs.front()) {
        return std::string();
    }
    const Expr& textArg = *c.arguments.front();
    if (textArg.kind == NodeKind::SpreadElement) return std::string();
    const std::string text = expr(textArg);
    const TypeNode& tn = *c.typeArgs.front();
    // Record T (a registered interface, or an inline object shape).
    if (std::optional<std::pair<std::string, std::string>> record =
            jsonRecordBuildFor(tn)) {
        needsJson_ = true;
        return "::cp3::runtime::json::verifyRecord(" + text +
               ", " + recordBuilderLambdaText(record->second) +
               ").has_value()";
    }
    // Primitive / primitive-array T.
    const std::optional<Type> mapped = typeFromTypeNode(tn);
    if (!mapped) return std::string();
    needsJson_ = true;
    if (const auto reader = nativeNumberReader(*mapped, "verify"); !reader.empty()) {
        return "::cp3::runtime::json::" + reader + "(" + text + ")";
    }
    if (mapped->kind == TypeKind::F64) return "::cp3::runtime::json::verifyNumber(" + text + ")";
    if (mapped->kind == TypeKind::String) return "::cp3::runtime::json::verifyString(" + text + ")";
    if (mapped->kind == TypeKind::Boolean) return "::cp3::runtime::json::verifyBoolean(" + text + ")";
    if (mapped->kind != TypeKind::Array || mapped->parts.empty()) {
        return std::string();
    }
    const TypeKind element = mapped->parts.front().kind;
    if (element == TypeKind::F64) return "::cp3::runtime::json::verifyArray<double>(" + text + ")";
    if (element == TypeKind::String) return "::cp3::runtime::json::verifyArray<std::string>(" + text + ")";
    if (element == TypeKind::Boolean) return "::cp3::runtime::json::verifyArray<bool>(" + text + ")";
    return std::string();
}

// JSON.stringifyToFile(Sync)<T>(path, value): the existing stringify fast
// paths serialize `value`, then the fs raw write replaces the destination
// (or the async fs write via a Promise, for the async form).
std::string Generator::emitJsonStringifyToFile(const CallExpr& c, bool sync) {
    if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1]) {
        return std::string();
    }
    const Expr* valueArg = c.arguments[1].get();
    if (valueArg->kind == NodeKind::SpreadElement) return std::string();
    if (c.arguments[0]->kind == NodeKind::SpreadElement) return std::string();
    const std::string text = stringifyFastValue(*valueArg, std::string());
    if (text.empty()) return std::string();
    needsFs_ = true;
    needsJsonFile_ = true;
    if (!sync) needsEventLoop_ = true;
    const std::string path = expr(*c.arguments[0]);
    const std::string helper = sync ? "stringifyToFileSync" : "stringifyToFile";
    return "::cp3::runtime::json::" + helper + "(" + path + ", " + text + ")";
}

}  // namespace cp3
