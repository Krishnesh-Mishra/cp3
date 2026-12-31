// =============================================================================
// src/sema/src/checks/type_check.cpp - type model helpers, shapes and type resolution.
//
// Defines the shared helpers over the frozen `Type` (widen / stripNullish /
// pretty / typeKey / ...), the implementation-private shape table, and
// `resolveType` + its per-node-kind helpers. Assignability lives in
// assignability.cpp (STYLE.md §8).
// =============================================================================
#include "detail/analyzer.h"
#include "cp3/core/shared_memory_types.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cp3/core/utility_types.hpp"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

// =============================================================================
// Helpers on the frozen Type
// =============================================================================
bool isAmbientType(const Type& t) {
    return t.kind == TypeKind::Object && t.name == kAmbientLabel;
}

// Can a rest object pattern read this source? A structural object shape is
// the case the Omit is defined for; a class instance is an object too, but
// its members are nominal, so the rest of one is not a shape. A nullish
// option is peeled: the rest reads the object it may hold.
bool isRestSource(const Type& t) {
    const Type peeled = stripNullish(t);
    if (peeled.isUnion()) return false;
    return peeled.kind == TypeKind::Object || peeled.kind == TypeKind::Class;
}

Type ambient() { return Type(TypeKind::Object, kAmbientLabel); }

Type elemOf(const Type& arrayLike) {
    if (arrayLike.isUnion() || arrayLike.isNullable()) {
        const Type* best = nullptr;
        for (const Type& m : arrayLike.parts) {
            if (m.isNullish()) continue;
            best = &m;
            break;
        }
        return best ? *best : Type::unknown();
    }
    return arrayLike.parts.empty() ? Type::unknown() : arrayLike.parts.front();
}

Type widen(const Type& t) { return t.isLiteral() ? t.literalBaseType() : t; }

// True when `raw` is a valid integer literal spelling (decimal/0x/0b/0o,
// `_` separators, optional sign) — used to tell an out-of-range integer from
// a fractional/exponent spelling.
bool isIntegerSpelling(const std::string& raw) {
    std::size_t i = 0;
    if (i < raw.size() && (raw[i] == '+' || raw[i] == '-')) ++i;
    int base = 10;
    if (i + 1 < raw.size() && raw[i] == '0') {
        const char p = raw[i + 1];
        if (p == 'x' || p == 'X') { base = 16; i += 2; }
        else if (p == 'b' || p == 'B') { base = 2; i += 2; }
        else if (p == 'o' || p == 'O') { base = 8; i += 2; }
    }
    bool saw = false;
    for (; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '_') continue;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0 || d >= base) return false;
        saw = true;
    }
    return saw;
}

// The native default of an un-annotated integer literal (v0.3.0 §3.2): the
// literal widens i32 -> i64 -> u64 -> i128 -> u128 until it fits. A spelling
// that does not fit u128 yields `error` (the caller reports CP3401); a
// fractional/exponent spelling keeps cp3 `number` (f64, the native float
// default).
Type defaultLiteralType(const Type& t) {
    if (!t.isLiteral() ||
        t.literalBase != TypeKind::F64) {
        return widen(t);
    }
    bool negative = false;
    unsigned __int128 magnitude = 0;
    if (t.numberRaw.empty()) return Type::f64();
    if (!parseExactIntegerLiteral(t.numberRaw, negative, magnitude)) {
        // A valid integer spelling that overflows u128 is a compile error
        // (the caller reports CP3401); a fractional/exponent spelling keeps
        // cp3 `number` (the f64 default).
        return isIntegerSpelling(t.numberRaw) ? Type::error() : Type::f64();
    }
    (void)negative;
    (void)magnitude;
    // Exact bounds use the source spelling: `18446744073709551615` defaults to
    // `u64`, `-9223372036854775808` to `i64`, and a value above 2^128-1 to
    // `error` (reported by the caller).
    static const char* const kWiden[] = {"i32", "i64", "u64", "i128", "u128"};
    for (const char* id : kWiden) {
        if (nativeCanRepresentLiteral(Type::native(id), t)) {
            return Type::native(id);
        }
    }
    return Type::error();
}

// The same default with the diagnostic the contract requires: a native-mode
// integer literal that does not fit u128 is a compile error (CP3401).
Type Analyzer::defaultLiteralTypeFor(const Type& t, const SourceSpan& span) {
    const Type result = defaultLiteralType(t);
    // Only a real number literal gets the diagnostic; an error-recovery value
    // (pretty "error") must not produce a second, misleading one.
    if (result.isError() && t.isLiteral() &&
        t.literalBase == TypeKind::F64) {
        report(diagcode::kTypeMismatch, span,
               "type mismatch: the integer literal '" +
                   (t.numberRaw.empty() ? pretty(t) : t.numberRaw) +
                   "' does not fit any native integer type (the widest is "
                   "u128)");
    }
    return result;
}

bool isNumberish(const Type& t) {
    return t.isNumber() || (t.isLiteral() && t.literalBase == TypeKind::F64);
}

bool isStringish(const Type& t) {
    return t.isString() || (t.isLiteral() && t.literalBase == TypeKind::String);
}

bool isPermissive(const Type& t) {
    return t.isError() || t.isUnknown() || isAmbientType(t);
}

Type stripNullish(const Type& t) {
    if (t.isNullable()) {
        return t.parts.empty() ? Type::unknown() : t.parts.front();
    }
    if (t.isUnion()) {
        std::vector<Type> keep;
        for (const Type& m : t.parts) {
            if (!m.isNullish()) keep.push_back(m);
        }
        if (keep.empty()) return Type::unknown();
        return Type::unionOf(std::move(keep));
    }
    if (t.isNullish()) return Type::unknown();
    return t;
}

bool isStaticallyNullish(const Type& t) {
    if (t.isNullish()) return true;
    if (t.isUnion() && !t.parts.empty()) {
        for (const Type& m : t.parts) {
            if (!m.isNullish()) return false;
        }
        return true;
    }
    return false;
}

bool hasNullish(const Type& t) {
    if (t.isNullish()) return true;
    if (t.isNullable()) return true;
    if (t.isUnion()) {
        for (const Type& m : t.parts) {
            if (m.isNullish()) return true;
        }
    }
    return false;
}

bool isTupleType(const Type& t) {
    return t.kind == TypeKind::Object && t.name.rfind("$t", 0) == 0;
}

bool isPromiseType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "Promise";
}

bool isEventEmitterType(const Type& t) {
    return t.kind == TypeKind::Class && t.name == "EventEmitter";
}

Type promiseOf(const Type& value) {
    Type p(TypeKind::Class, "Promise");
    p.parts.push_back(value);
    return p;
}

Type promiseValue(const Type& t) {
    if (!isPromiseType(t) || t.parts.empty()) return Type::unknown();
    return t.parts.front();
}

std::string pretty(const Type& t) {
    switch (t.kind) {
        case TypeKind::Error: return "error";
        case TypeKind::Unknown: return "unknown";
        case TypeKind::F64: return "f64";
        case TypeKind::String: return "string";
        case TypeKind::Boolean: return "bool";
        case TypeKind::Undefined: return "undefined";
        case TypeKind::Null: return "null";
        case TypeKind::Void: return "void";
        case TypeKind::Array:
            return t.parts.empty() ? "array" : pretty(t.parts.front()) + "[]";
        case TypeKind::Function: return prettyFunction(t);
        case TypeKind::Union: {
            if (t.parts.empty()) return "never";
            std::string out;
            for (std::size_t i = 0; i < t.parts.size(); ++i) {
                if (i != 0) out += " | ";
                out += pretty(t.parts[i]);
            }
            return out;
        }
        case TypeKind::Nullable:
            return (t.parts.empty() ? std::string("unknown")
                                    : pretty(t.parts.front())) +
                   " | null | undefined";
        case TypeKind::Object:
            if (t.name == kAmbientLabel) return "object";
            if (isTupleType(t)) return "tuple";
            return "object";
        case TypeKind::Class:
            if (isPromiseType(t)) {
                return "Promise<" +
                       (t.parts.empty() ? std::string("unknown")
                                        : pretty(t.parts.front())) +
                       ">";
            }
            return t.name.empty() ? "class" : t.name;
        case TypeKind::Enum: return t.name.empty() ? "enum" : t.name;
        case TypeKind::TypeParam: return t.name.empty() ? "type parameter" : t.name;
        case TypeKind::Native:
            return t.name.empty() ? "native" : t.name;
        case TypeKind::Literal:
            switch (t.literalBase) {
                case TypeKind::F64: return "f64";
                case TypeKind::String: return "string";
                case TypeKind::Boolean: return "bool";
                default: return "literal";
            }
    }
    return "unknown";
}

std::string prettyFunction(const Type& t) {
    std::string out = "(";
    if (t.parts.size() >= 2) {
        for (std::size_t i = 0; i + 1 < t.parts.size(); ++i) {
            if (i != 0) out += ", ";
            out += pretty(t.parts[i]);
        }
    }
    out += ") => ";
    out += t.parts.empty() ? "unknown" : pretty(t.parts.back());
    return out;
}

// =============================================================================
// Mixed-arithmetic suggestion helper (CP3411): names the source text of the
// offending operand and the conversion that restores a numeric expression.
// =============================================================================
static bool isArithmeticNumeric(const Type& t) {
    if (t.isUnion()) return false;  // a union operand needs conversion, not an anchor
    if (isNumberish(t)) return true;
    if (isNativeType(t)) return true;
    if (t.isLiteral() && t.literalBase == TypeKind::F64) return true;
    return false;
}

std::string Analyzer::sourceSlice(const Expr* e) const {
    if (!e || !e->span.file) return {};
    return std::string(e->span.file->slice(e->span));
}

std::vector<std::string> Analyzer::mixedMathHints(const BinaryExpr* be,
                                                  const Type& l, const Type& r) const {
    std::vector<std::string> out;
    const bool lN = isArithmeticNumeric(l);
    const bool rN = isArithmeticNumeric(r);
    const std::string lText = be && be->left ? sourceSlice(be->left.get()) : std::string{};
    const std::string rText = be && be->right ? sourceSlice(be->right.get()) : std::string{};
    const char* target = "f64";
    const Expr* offender = nullptr;

    if (lN && !rN) {
        offender = be && be->right ? be->right.get() : nullptr;
        const Type& other = l;
        if (isNativeType(other)) target = other.name.c_str();
    } else if (rN && !lN) {
        offender = be && be->left ? be->left.get() : nullptr;
        const Type& other = r;
        if (isNativeType(other)) target = other.name.c_str();
    }
    if (offender != nullptr) {
        const std::string text = sourceSlice(offender);
        if (!text.empty()) {
            out.push_back("convert '" + text + "' with parseTo(" + text + ", " +
                          target + ")");
        } else {
            out.push_back(std::string("convert the other operand with parseTo(x, ") +
                          target + ")");
        }
        return out;
    }
    // No plainly-numeric anchor (string vs number, boolean vs string, ...): give
    // the two source texts so the author can decide which side to change.
    out.push_back("both operands differ in kind ('" +
                  (lText.empty() ? std::string("<left>") : lText) + "' vs '" +
                  (rText.empty() ? std::string("<right>") : rText) +
                  "'); convert one side explicitly (e.g. parseTo<f64>(it.length))");
    return out;
}

// Percent-escapes `%` and `|` so a payload never corrupts the pipe-delimited
// shape-label encoding. Injective; used for literal field keys so codegen's
// pipe-separated label parser can read the base spelling of a literal while
// sema keeps the full value for deduplication.
static std::string percentEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (const char c : s) {
        if (c == '%') {
            out += "%25";
        } else if (c == '|') {
            out += "%7C";
        } else {
            out += c;
        }
    }
    return out;
}

std::string typeKey(const Type& t) {
    if (t.isLiteral()) {
        // A literal spells its base primitive in the label: codegen only
        // reads the kind (number/string/boolean) and spells the struct
        // field accordingly, so the payload is free to carry the exact
        // value for sema's deduplication. The `kind|payload|` shape keeps
        // every part pipe-terminated, matching the non-literal encoding.
        std::string payload;
        switch (t.literalBase) {
            case TypeKind::F64:
                payload = t.numberRaw.empty() ? std::to_string(t.numberValue)
                                              : t.numberRaw;
                break;
            case TypeKind::String:
                payload = percentEscape(t.stringValue);
                break;
            case TypeKind::Boolean:
                payload = t.boolValue ? "T" : "F";
                break;
            default:
                payload = "?";
                break;
        }
        return std::string(typeKindName(t.literalBase)) + "|" + payload + "|";
    }
    std::string s = typeKindName(t.kind);
    s += '|';
    s += t.name;
    s += '|';
    for (const Type& p : t.parts) {
        s += '<';
        s += typeKey(p);
        s += '>';
    }
    return s;
}

bool hasFieldNamed(const std::vector<Field>& fields, const std::string& name) {
    for (const Field& f : fields) {
        if (f.name == name) return true;
    }
    return false;
}

// =============================================================================
// Shapes
// =============================================================================
Shape* Analyzer::shapeOf(const Type& t) {
    if (t.kind != TypeKind::Object) return nullptr;
    const auto it = shapes_.find(t.name);
    return it == shapes_.end() ? nullptr : &it->second;
}

Type Analyzer::makeObjectType(std::vector<Field> fields, bool open, bool tuple,
                              std::vector<Type> tupleElems, Type indexType,
                              bool hasIndex) {
    if (open) {
        return ambient();
    }
    std::string label;
    if (tuple) {
        label = "$t[";
        for (const Type& e : tupleElems) {
            label += typeKey(e);
            label += ',';
        }
        label += ']';
    } else {
        label = "$o{";
        for (const Field& f : fields) {
            label += f.name;
            label += f.optional ? "?" : "";
            label += ':';
            label += typeKey(f.type);
            label += ',';
        }
        if (hasIndex) {
            label += "*:";
            label += typeKey(indexType);
            label += ',';
        }
        label += '}';
    }
    if (shapes_.find(label) == shapes_.end()) {
        Shape s;
        s.fields = std::move(fields);
        s.tuple = tuple;
        s.tupleElems = tupleElems;  // copied: the type below keeps them too
        s.hasIndex = hasIndex;
        s.indexType = std::move(indexType);
        shapes_.emplace(label, std::move(s));
    }
    Type t(TypeKind::Object, label);
    // A tuple's element types ride in `parts` so downstream consumers (codegen)
    // can classify the tuple without decoding the shape label.
    if (tuple) t.parts = std::move(tupleElems);
    return t;
}

const Field* Analyzer::findField(const Shape* shape,
                                 const std::string& name) const {
    if (!shape) return nullptr;
    for (const Field& f : shape->fields) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

// =============================================================================
// The Omit operation (the rest object of a destructuring pattern)
// =============================================================================
// `let { a, ...rest } = obj` types `rest` as the source's shape MINUS the
// properties the pattern named (TypeScript's Omit). The omitted shape is a
// shape of its own: the kept fields, in the order the source declared them.
//
// A source without an enumerable shape has no Omit: an open shape (ambient)
// accepts any property, a class is nominal, and a primitive is not an object
// at all. Those keep the `unknown` type, and the use site reports why.
Type Analyzer::omitShape(const Type& source,
                         const std::vector<std::string>& named) {
    const Shape* sh = shapeOf(source);
    if (sh == nullptr || sh->open) return Type::unknown();
    std::vector<Field> kept;
    for (const Field& f : sh->fields) {
        if (std::find(named.begin(), named.end(), f.name) != named.end()) {
            continue;
        }
        kept.push_back(f);
    }
    return makeObjectType(std::move(kept), false, false, {});
}

// =============================================================================
// Built-in utility types: Partial / Required / Readonly / Pick / Omit / Record
// =============================================================================
// The transforms below are pure over the resolved shape's field list (see
// `Analyzer::resolveNamedType`, which applies them and publishes the result
// through the ordinary `resolveType` side table - codegen reads the resolved
// shape exactly like any other object shape; there is no runtime metadata).
// Full design: docs/design/utility-types.md.

namespace {

// The field names a Pick/Omit/Record key type stands for: a string (or
// integral number) literal, or a union of them. False when the key type is
// anything else (`string` without a literal, a type parameter, ...): the
// caller reports CP3401 and keeps `unknown`.
bool utilityKeysOf(const Type& keys, std::vector<std::string>& out) {
    out.clear();
    const auto one = [&out](const Type& t) -> bool {
        if (t.isLiteral() && t.literalBase == TypeKind::String) {
            out.push_back(t.stringValue);
            return true;
        }
        if (t.isLiteral() && t.literalBase == TypeKind::F64) {
            const double v = t.numberValue;
            if (v == static_cast<double>(static_cast<long long>(v))) {
                out.push_back(std::to_string(static_cast<long long>(v)));
                return true;
            }
        }
        return false;
    };
    if (keys.isUnion()) {
        for (const Type& m : keys.parts) {
            if (!one(m)) return false;
        }
        return true;
    }
    return one(keys);
}

// True when `keys` is a union whose every member is a string/number literal
// (the closed `Record<"a" | "b", V>` form). A single literal is *not* closed:
// it canonicalizes to `Map<string, V>` like `Record<string, V>` does.
bool isClosedLiteralKeys(const Type& keys) {
    if (!keys.isUnion() || keys.parts.empty()) return false;
    std::vector<std::string> tmp;
    return utilityKeysOf(keys, tmp);
}

// The v0.2.6 built-in utilities. They are deliberately NOT part of the frozen
// `UtilityKind` vocabulary in cp3/core/utility_types.hpp; the six names there
// stay as they are and these five live here, matching the placement rule
// (they are checked after the user alias/interface/type-name lookups, so a
// user-declared `Parameters` shadows the builtin exactly as the six do).
enum class ClosedUtility {
    Parameters,
    ReturnType,
    ConstructorParameters,
    InstanceType,
    Awaited,
};

std::optional<ClosedUtility> closedUtilityOf(const std::string& name) {
    if (name == "Parameters") return ClosedUtility::Parameters;
    if (name == "ReturnType") return ClosedUtility::ReturnType;
    if (name == "ConstructorParameters") return ClosedUtility::ConstructorParameters;
    if (name == "InstanceType") return ClosedUtility::InstanceType;
    if (name == "Awaited") return ClosedUtility::Awaited;
    return std::nullopt;
}

const char* closedUtilityName(ClosedUtility kind) {
    switch (kind) {
        case ClosedUtility::Parameters: return "Parameters";
        case ClosedUtility::ReturnType: return "ReturnType";
        case ClosedUtility::ConstructorParameters: return "ConstructorParameters";
        case ClosedUtility::InstanceType: return "InstanceType";
        case ClosedUtility::Awaited: return "Awaited";
    }
    return "unknown";
}

}  // namespace

// =============================================================================
// Type resolution
// =============================================================================
// Every resolved type annotation is published into the `SemaResult` side table
// (D1), so codegen can look a `TypeNode`'s resolved type up by node id
// (`sema.typeOf`) instead of re-deriving it structurally - the resolved model
// carries object shapes and generic arguments (`Thread<In, Out>`) a structural
// re-parse cannot reconstruct.
Type Analyzer::resolveType(TypeNode& node) {
    // An imported class's annotations use its defining unit's imports.
    if (importedClassOwnerSema_ != nullptr) {
        if (const Type* resolved = importedClassOwnerSema_->typeOf(node.nodeId)) {
            if (!resolved->isUnknown() && !resolved->isError()) {
                if (resolved->kind == TypeKind::Object)
                    registerImportedObjectShape(resolved->name);
                return withType(node, *resolved);
            }
        }
    }
    return withType(node, resolveTypeInner(node));
}

Type Analyzer::resolveTypeInner(TypeNode& node) {
    switch (node.kind) {
        case NodeKind::NamedType:
            return resolveNamedType(static_cast<NamedType&>(node));
        case NodeKind::UnionType:
            return resolveUnionType(static_cast<UnionType&>(node));
        case NodeKind::ArrayType:
            return resolveArrayType(static_cast<ArrayType&>(node));
        case NodeKind::TupleType:
            return resolveTupleType(static_cast<TupleType&>(node));
        case NodeKind::FunctionType:
            return resolveFunctionType(static_cast<FunctionType&>(node));
        case NodeKind::ObjectType:
            return resolveObjectType(static_cast<ObjectType&>(node));
        case NodeKind::PrefixedType:
            return resolvePrefixedType(static_cast<PrefixedType&>(node));
        case NodeKind::LiteralType:
            return resolveLiteralType(static_cast<LiteralType&>(node));
        case NodeKind::ParenthesizedType: {
            auto& p = static_cast<ParenthesizedType&>(node);
            return p.inner ? resolveType(*p.inner) : Type::unknown();
        }
        case NodeKind::TypeofType:
            return resolveTypeofType(static_cast<TypeofType&>(node));
        case NodeKind::KeyofType:
            return resolveKeyofType(static_cast<KeyofType&>(node));
        case NodeKind::IndexedAccessType:
            return resolveIndexedAccessType(static_cast<IndexedAccessType&>(node));
        default:
            return Type::unknown();
    }
}

// The primitive a type name spells (`number`, `string`, `boolean`, `void`,
// `undefined`, `null`, `unknown`, `never`, `object`). False when the name is
// not one of them.
bool Analyzer::primitiveTypeOf(const std::string& name, Type& out,
                               const SourceSpan& span) {
    // v0.3.0 §3.1: `number` and `boolean` are the typescript-mode spellings of
    // the double/bool values; a native-mode package must use the native names.
    // `bigint` is not a cp3 type in any mode.
    if (name == "number" || name == "boolean") {
        report(diagcode::kUnknownType, span,
               "unsupported type '" + name +
                   "'. Use '" +
                   (name == "number" ? std::string("f64")
                                     : std::string("bool")) +
                   "'");
        out = name == "number" ? Type::f64() : Type::boolean();
        return true;
    }
    if (name == "bigint") {
        report(diagcode::kUnknownType, span,
               "the 'bigint' type is not a cp3 type");
        out = Type::unknown();
        return true;
    }
    if (name == "string") { out = Type::string(); return true; }
    if (name == "undefined") { out = Type::undefined(); return true; }
    if (name == "null") { out = Type::nullType(); return true; }
    if (name == "void") { out = Type::voidType(); return true; }
    if (name == "object") { out = ambient(); return true; }
    if (name == "unknown" || name == "never") { out = Type::unknown(); return true; }
    return false;
}

// The instantiated shape of a generic interface (D26): the type arguments are
// substituted into the interface's members, so `Box<number>` is the shape
// `{ value: number }`.
Type Analyzer::resolveGenericInterface(const std::string& name,
                                       const std::vector<Type>& args) {
    const auto& generic = genericInterfaces_.at(name);
    std::vector<Field> fields = generic.fields;
    for (Field& f : fields) {
        f.type = substituteTypeParams(f.type, generic.typeParams, args);
    }
    Type indexType;
    if (generic.hasIndex) {
        indexType = substituteTypeParams(generic.indexType, generic.typeParams,
                                         args);
    }
    return makeObjectType(std::move(fields), generic.open, false, {},
                          std::move(indexType), generic.hasIndex);
}

Type Analyzer::resolveNamedType(NamedType& nt) {
    if (!nt.name.empty()) usedNames_.insert(nt.name);
    // Type arguments are resolved eagerly (both for their own diagnostics and
    // for the generic types M1 does model: `Promise<T>`, the concurrency
    // channel types and user classes).
    std::vector<Type> args;
    for (auto& ta : nt.typeArgs) {
        if (!ta) continue;
        // Slice B: `Array<T>` is the generic spelling of `T[]`, so a
        // union element's own gate runs under the array depth (the
        // heterogeneous-array category, exactly as resolveArrayType
        // does for the `T[]` spelling) instead of the union category.
        // The Array branch below then re-checks the expanded array at
        // this use site; same-line reports dedupe to one CP3423.
        const bool arraySpelling = nt.name == "Array";
        if (arraySpelling) ++arrayTypeDepth_;
        args.push_back(resolveType(*ta));
        if (arraySpelling) --arrayTypeDepth_;
    }
    const bool hasArg = !args.empty();
    const Type firstArg = hasArg ? args.front() : Type::unknown();
    if (const auto known = typeNames_.find(nt.name); known != typeNames_.end()) {
        Type message = resolveMessagingType(known->second, args, nt.span);
        if (!message.isUnknown()) return message;
    }
    if (const auto known = typeNames_.find(nt.name);
        known != typeNames_.end() && isSharedMemoryType(known->second)) {
        Type type = known->second;
        if (type.name == kSharedBufferType && args.empty()) return type;
        if (type.name == kSharedArrayType && args.size() == 1 &&
            isSharedIntegerType(firstArg)) {
            type.parts = std::move(args);
            return type;
        }
        report(diagcode::kInvalidTypeArgument, nt.span,
               type.name == kSharedArrayType
                   ? "SharedArray requires one fixed-width integer type argument"
                   : "SharedArrayBuffer has no type arguments");
        return Type::error();
    }
    // -------------------------------------------------------------------------
    // Generic constraints/defaults (`<T extends X = Y>`, ROADMAP L "Generic
    // constraints and defaults"): instantiation checking against
    // `GenericParamSpec` (cp3/core/utility_types.hpp). See
    // docs/design/generic-constraints.md.
    //
    // Encoding contract for a resolved `TypeKind::TypeParam` (the producer
    // side - `registerTypeParams` / `enterClassTypeParams`, outside this
    // file's allowed set - must honour it): `parts[0]`, when present, is the
    // resolved `extends` constraint (the pre-existing convention, already
    // used by generic function calls in generic_check.cpp), and `parts[1]`,
    // when present, is the resolved `= Y` default. `GenericParamSpec` is
    // the wider record that also carries the parameter name and the
    // hasConstraint/hasDefault flags, so the check below is written once
    // against the spec instead of re-deriving it per declaration kind.
    //
    // The specs for an alias/interface/class are recovered here from the
    // `TypeParam` leaves of its already-resolved body (alias body,
    // interface fields, class member/signature types): a leaf names its
    // parameter and carries its constraint/default in the slots above.
    // A parameter that never occurs in the body carries no leaf to recover
    // from and is therefore unchecked - the producer must store the specs
    // beside the name lists to close that gap (design doc, "Producer
    // contract"); this consumer is what activates the moment the leaves
    // carry the slots.
    // -------------------------------------------------------------------------
    auto collectSpecs = [&](const std::vector<std::string>& names,
                            const std::vector<Type>& bodies) {
        std::vector<GenericParamSpec> specs;
        specs.reserve(names.size());
        for (const std::string& n : names) {
            GenericParamSpec s;
            s.name = n;
            specs.push_back(std::move(s));
        }
        std::function<void(const Type&)> walk = [&](const Type& t) {
            if (t.kind == TypeKind::TypeParam) {
                for (std::size_t i = 0; i < names.size(); ++i) {
                    if (names[i] != t.name) continue;
                    if (!t.parts.empty() && !t.parts.front().isUnknown() &&
                        !specs[i].hasConstraint) {
                        specs[i].constraint = t.parts.front();
                        specs[i].hasConstraint = true;
                    }
                    if (t.parts.size() >= 2 && !t.parts[1].isUnknown() &&
                        !specs[i].hasDefault) {
                        specs[i].defaultType = t.parts[1];
                        specs[i].hasDefault = true;
                    }
                }
            }
            if (t.kind == TypeKind::Object) {
                Shape* sh = shapeOf(t);
                if (sh != nullptr) {
                    if (sh->tuple) {
                        for (const Type& e : sh->tupleElems) walk(e);
                    } else {
                        for (const Field& f : sh->fields) walk(f.type);
                    }
                }
            }
            for (const Type& p : t.parts) walk(p);
        };
        for (const Type& b : bodies) walk(b);
        return specs;
    };
    // True when `t` mentions the type parameter `name` (a self-referential
    // constraint such as `T extends Box<T>` cannot be decided by
    // `wouldAccept` and is treated permissively).
    auto mentionsParam = [&](const Type& t, const std::string& name) {
        std::function<bool(const Type&)> has = [&](const Type& x) {
            if (x.kind == TypeKind::TypeParam && x.name == name) return true;
            if (x.kind == TypeKind::Object) {
                Shape* sh = shapeOf(x);
                if (sh != nullptr) {
                    if (sh->tuple) {
                        for (const Type& e : sh->tupleElems)
                            if (has(e)) return true;
                    } else {
                        for (const Field& f : sh->fields)
                            if (has(f.type)) return true;
                    }
                }
            }
            for (const Type& p : x.parts)
                if (has(p)) return true;
            return false;
        };
        return has(t);
    };
    // Checks the provided arguments against the specs (CP3412 on a
    // violation) and fills the missing ones from their defaults into
    // `effArgs` (which starts as the provided list). Returns false when any
    // provided argument violates its constraint, in which case the caller
    // resolves the instantiation to `unknown` (fail-closed, mirroring the
    // excess-arity CP3418 legs). Only *provided* arguments are checked: a
    // default that violates its own constraint is a declaration-site error
    // (the producer's job), and reporting it at every use site would point
    // at the wrong span.
    auto checkInstantiation =
        [&](const std::string& kind, const std::string& declName,
            const std::vector<GenericParamSpec>& specs,
            std::vector<Type>& effArgs) -> bool {
        const std::size_t provided = effArgs.size();
        std::unordered_map<std::string, Type> known;
        for (std::size_t i = 0; i < specs.size(); ++i) {
            if (i < effArgs.size()) {
                known[specs[i].name] = effArgs[i];
            } else if (specs[i].hasDefault) {
                // A default may mention earlier parameters
                // (`<T, U extends T = T>`); substitute what is known.
                Type d = substituteType(specs[i].defaultType, known);
                known[specs[i].name] = d;
                effArgs.push_back(std::move(d));
            }
        }
        bool ok = true;
        const std::size_t checked =
            provided < specs.size() ? provided : specs.size();
        for (std::size_t i = 0; i < checked; ++i) {
            const GenericParamSpec& spec = specs[i];
            if (!spec.hasConstraint) continue;
            const Type& arg = effArgs[i];
            // Cascade suppression, mirroring generic_check.cpp: an
            // unknown/error/ambient argument or constraint carries no
            // information, and a type-parameter argument is accepted by
            // `wouldAccept` unconditionally (its own constraint is not
            // compared here).
            if (arg.isUnknown() || arg.isError() || isAmbientType(arg))
                continue;
            std::unordered_map<std::string, Type> earlier;
            for (std::size_t j = 0; j < i; ++j) {
                earlier[specs[j].name] = effArgs[j];
            }
            Type constraint = substituteType(spec.constraint, earlier);
            if (constraint.isUnknown() || isAmbientType(constraint)) continue;
            if (mentionsParam(constraint, spec.name)) continue;
            if (wouldAccept(arg, constraint, false)) continue;
            ok = false;
            std::string cname = pretty(constraint);
            auto spelled = typeParamConstraintNames_.find(typeKey(constraint));
            if (spelled != typeParamConstraintNames_.end()) {
                cname = spelled->second;
            }
            report(diagcode::kConstraintNotSatisfied, nt.span,
                   "type argument '" + pretty(arg) +
                       "' does not satisfy the constraint '" + cname +
                       "' of type parameter '" + spec.name + "' in " + kind +
                       " '" + declName + "'");
        }
        return ok;
    };
    // The concurrency channel types (D80, spec 13): ambient generic classes.
    // `Thread<In, Out>` types the worker entry's parameter; `Worker<In, Out>`
    // is the main side's handle type. Both are nominal Class types whose parts
    // are the resolved direction types, in order - the single source of truth
    // codegen reads back through the type-node side table. `undefined` in a
    // direction spells an empty direction: the direction can never carry a
    // value, so sends into it are a compile error and its listener is nullary.
    // Codegen keys the empty direction off the void sentinel (`ThreadHandle<T,
    // void>` -> `VoidSlot`), which the retired `void` spelling used to supply.
    if (nt.name == "Thread" || nt.name == "Worker" || nt.name == "WorkerRequest" ||
        nt.name == "PoolThread" || nt.name == "WorkerPool") {
        Type channel(TypeKind::Class, nt.name);
        const bool pool = nt.name == "PoolThread" || nt.name == "WorkerPool";
        // Two-direction workers predate std/concurrency. Keep them ambient,
        // but require explicit imports for the protocol and pool APIs.
        if ((pool || nt.name == "WorkerRequest" || args.size() == 1) &&
            !typeNames_.count(nt.name)) {
            const std::string code = "import { " + nt.name + " } from \"std/concurrency\";";
            reportSuggestive("CP3920", nt.span, "'" + nt.name +
                             "' needs an explicit import. Add " + code, {"Add " + code},
                             DiagnosticEdit{1, 1, 1, 1, code + "\n"});
        }
        if (nt.name == "WorkerRequest" && args.size() != 1) {
            report("CP3940", nt.span, "Use WorkerRequest<Protocol> for a retained worker request");
            return Type::error();
        }
        if (args.size() == 1) {
            const Shape* shape = shapeOf(args.front());
            if (!shape || shape->open) {
                report("CP3940", nt.span, "Expected a worker protocol interface with typed fields");
                return Type::error();
            }
            auto direction = [&](const char* name) {
                const Field* field = findField(shape, name);
                return field ? field->type : Type::voidType();
            };
            if (nt.name == "WorkerRequest") {
                Type request(TypeKind::Class, "$workerRequest");
                request.parts = {direction("request"), direction("response")};
                if (request.parts[0].isVoid() || request.parts[1].isVoid()) {
                    report("CP3940", nt.span, "WorkerRequest needs a protocol with request and response fields");
                }
                return request;
            }
            channel.parts = {direction(pool ? "broadcast" : "messageIn"),
                             direction(pool ? "event" : "messageOut"),
                             direction(pool ? "task" : "request"),
                             direction(pool ? "result" : "response"),
                             direction("closeResult")};
            if (channel.parts[2].isVoid() != channel.parts[3].isVoid() ||
                (pool && channel.parts[2].isVoid())) {
                report("CP3940", nt.span, pool
                    ? "PoolThread needs both task and result in its protocol"
                    : "Declare both request and response in the Thread protocol");
            }
            return channel;
        }
        channel.parts.reserve(args.size());
        for (const Type& arg : args) {
            channel.parts.push_back(arg.isUndefined() ? Type::voidType() : arg);
        }
        return channel;
    }
    if (nt.name == "any") {
        checkBannedAny(nt.span);
        return ambient();
    }
    // Ledger K (docs/design/remove-void-unknown.md): the `void` and
    // `unknown` spellings are retired as annotations. `void` always means
    // "this returns nothing" -> the language says `undefined`; an untyped
    // value is spelled `object`, and anything else takes the concrete type.
    // This is the one choke point for every annotation position (variables,
    // parameters, return types, type aliases, type arguments, ...) because
    // resolveType recurses through union/array/tuple/function/object
    // nodes into resolveNamedType, so nested spellings (`Promise<void>`,
    // `void[]`, `unknown | null`) are caught by recursion. It fires on the
    // source spelling only: the internal `Type::unknown()` /
    // `Type::voidType()` sentinels (errors, inference) are untouched, so
    // nothing cascades. `void` resolves to `undefined` so a misannotated
    // program still type-checks against the intended type (and codegen
    // sees a representable type); `unknown` keeps the unknown sentinel
    // for the same reason (the error is already reported). Precedence
    // matches the old primitive lookup below: a user type or type
    // parameter named `void`/`unknown` was already unnameable (the keyword
    // token wins), so no behaviour changes beyond the diagnostic.
    if (nt.name == "void") {
        report(diagcode::kVoidTypeBanned, nt.span,
               "invalid type 'void'. Use 'undefined' for a function without a result");
        return Type::undefined();
    }
    if (nt.name == "unknown") {
        report(diagcode::kUnknownTypeBanned, nt.span,
               "invalid type 'unknown'. Use a concrete type, or "
               "'object' for an untyped value");
        return Type::unknown();
    }
    Type primitive;
    if (primitiveTypeOf(nt.name, primitive, nt.span)) return primitive;
    // `Promise<T>` is the one built-in generic (spec §14): a nominal class type
    // carrying its value type. A bare `Promise` is `Promise<unknown>`.
    if (nt.name == "Promise") {
        return promiseOf(hasArg ? firstArg : Type::unknown());
    }
    // `Array<T>` is the generic spelling of `T[]` (docs/standard-library §03
    // accepts the `Array<number>(n)` value form; the type form is the same
    // element rule). One type argument is required; `T[]` is the same type.
    if (nt.name == "Array") {
        if (!hasArg) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   "'Array' takes exactly one type argument; write "
                   "'Array<T>' or 'T[]'");
            return Type::array(Type::unknown());
        }
        if (args.size() > 1) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   "'Array' takes exactly one type argument; got " +
                       std::to_string(args.size()));
        }
        Type result = Type::array(firstArg);
        if (args.size() == 1) {
            // Slice B: creating the array representation needs the
            // heterogeneous-array acknowledgement at this use site
            // (directive above this node's line, or package config);
            // a union-category acknowledgement never satisfies it.
            // requirePerfAckForExpandedType walks nested arrays to the
            // element union and marks that copy (and the array root)
            // perfAcked when satisfied; grandfathered/non-hetero
            // elements return untouched. A named element alias passes
            // its alias record so an array-acknowledged alias carries.
            std::string argAlias;
            const std::string* aliasPtr = nullptr;
            if (nt.typeArgs.size() == 1 && nt.typeArgs.front() &&
                nt.typeArgs.front()->kind == NodeKind::NamedType) {
                argAlias =
                    static_cast<const NamedType&>(*nt.typeArgs.front()).name;
                if (!argAlias.empty()) aliasPtr = &argAlias;
            }
            requirePerfAckForExpandedType(result, nt.span,
                                          /*unwrapArrays*/ true, aliasPtr);
        }
        return result;
    }
    // The nominal `Buffer` language builtin: the annotation resolves
    // against the ambient binding (always in scope, no import). A user
    // declaration named `Buffer` shadows the builtin binding and falls
    // through to the type-name table below.
    if (isByteBufferTypeName(nt.name)) {
        Binding b;
        if (lookup(nt.name, b) && b.isAmbient) return byteBufferType();
    }
    // `Blob`/`File` language builtins: the same ambient resolution.
    if (isByteBlobTypeName(nt.name)) {
        Binding b;
        if (lookup(nt.name, b) && b.isAmbient)
            return Type::named(TypeKind::Class, nt.name);
    }
    if (isTextTypeName(nt.name)) {
        Binding b;
        if (lookup(nt.name, b) && b.isAmbient)
            return Type::named(TypeKind::Class, nt.name);
    }

    // A type alias names a type: a generic alias substitutes its type
    // arguments into the aliased type (`Pair<number>` is `[number, number]`).
    // Instantiation is checked here: arity (CP3418), then constraints
    // (CP3412) and default-fill against the recovered `GenericParamSpec`s,
    // then substitution. A missing argument with no default keeps today's
    // permissive bare-parameter behaviour.
    if (typeAliasParams_.count(nt.name) != 0) {
        const auto& params = typeAliasParams_.at(nt.name);
        if (args.size() > params.size()) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   "type alias '" + nt.name + "' expects " +
                       std::to_string(params.size()) +
                       " type argument(s); got " +
                       std::to_string(args.size()));
            return Type::unknown();
        }
        const auto baseIt = typeNames_.find(nt.name);
        if (baseIt == typeNames_.end()) return Type::unknown();
        const std::vector<GenericParamSpec> specs =
            collectSpecs(params, {baseIt->second});
        std::vector<Type> effArgs = args;
        if (!checkInstantiation("type alias", nt.name, specs, effArgs)) {
            return Type::unknown();
        }
        // Shape-aware substitution: `substituteTypeParams` (declarations.cpp)
        // only walks `Type::parts`, so a generic alias whose body is an
        // object shape (`type Box<T> = { value: T }`) would keep its bare
        // `T`. This walk also substitutes inside object/tuple shapes, which
        // is what makes `Box<number>` the shape `{ value: number }`.
        std::function<Type(const Type&)> subst = [&](const Type& t) -> Type {
            if (t.kind == TypeKind::TypeParam) {
                for (std::size_t i = 0; i < params.size(); ++i) {
                    if (params[i] != t.name) continue;
                    if (i < effArgs.size()) return effArgs[i];
                    return t;  // missing argument: permissive bare parameter
                }
                return t;
            }
            if (t.kind == TypeKind::Object) {
                Shape* sh = shapeOf(t);
                if (!sh) return t;
                if (sh->tuple) {
                    std::vector<Type> elems;
                    elems.reserve(sh->tupleElems.size());
                    for (const Type& e : sh->tupleElems) elems.push_back(subst(e));
                    return makeObjectType({}, false, true, std::move(elems));
                }
                if (sh->open || sh->fields.empty()) return t;
                std::vector<Field> fields;
                fields.reserve(sh->fields.size());
                for (const Field& f : sh->fields) {
                    fields.push_back(Field{f.name, subst(f.type), f.optional});
                }
                return makeObjectType(std::move(fields), false, false, {});
            }
            Type out = t;
            for (Type& part : out.parts) part = subst(part);
            return out;
        };
        Type result = subst(baseIt->second);
        // Slice A: an instantiation that itself forms a heterogeneous
        // union (or array of one) is gated where it is used.
        requirePerfAckForExpandedType(result, nt.span,
                                      /*unwrapArrays*/ true, &nt.name);
        return result;
    }
    // A generic interface (D26): the type arguments are substituted into the
    // interface's members, so `Box<number>` is the shape `{ value: number }`.
    // Instantiation is checked here first: arity (CP3418), then constraints
    // (CP3412) and default-fill against the recovered specs.
    if (genericInterfaces_.count(nt.name) != 0) {
        const auto& gi = genericInterfaces_.at(nt.name);
        if (args.size() > gi.typeParams.size()) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   "interface '" + nt.name + "' expects " +
                       std::to_string(gi.typeParams.size()) +
                       " type argument(s); got " +
                       std::to_string(args.size()));
            return Type::unknown();
        }
        std::vector<Type> bodies;
        bodies.reserve(gi.fields.size());
        for (const Field& f : gi.fields) bodies.push_back(f.type);
        const std::vector<GenericParamSpec> specs =
            collectSpecs(gi.typeParams, bodies);
        std::vector<Type> effArgs = args;
        if (!checkInstantiation("interface", nt.name, specs, effArgs)) {
            return Type::unknown();
        }
        return resolveGenericInterface(nt.name, effArgs);
    }
    const auto it = typeNames_.find(nt.name);
    if (it != typeNames_.end()) {
        Type base = it->second;
        // A user class instantiation (`Box<number>`): the type arguments are
        // carried in `parts` for member substitution and codegen spelling.
        // An excess argument list for a known generic class is CP3418; its
        // provided arguments are then checked against the recovered specs
        // (CP3412) and missing ones filled from defaults, so a bare
        // `Box` for `class Box<T = number>` carries `number`. A class the
        // unit does not know keeps the permissive fallthrough.
        if (base.kind == TypeKind::Class) {
            if (const ClassInfo* ci = findClass(nt.name)) {
                if (args.size() > ci->typeParamNames.size()) {
                    report(diagcode::kInvalidTypeArgument, nt.span,
                           "class '" + nt.name + "' expects " +
                               std::to_string(ci->typeParamNames.size()) +
                               " type argument(s); got " +
                               std::to_string(args.size()));
                    return Type::unknown();
                }
                std::vector<Type> bodies;
                for (const ClassMemberInfo& m : ci->members) {
                    bodies.push_back(m.type);
                    for (const Type& p : m.sig.params) bodies.push_back(p);
                    bodies.push_back(m.sig.ret);
                }
                for (const Type& p : ci->ctorSig.params) bodies.push_back(p);
                bodies.push_back(ci->ctorSig.ret);
                const std::vector<GenericParamSpec> specs =
                    collectSpecs(ci->typeParamNames, bodies);
                std::vector<Type> effArgs = args;
                if (!checkInstantiation("class", nt.name, specs, effArgs)) {
                    return Type::unknown();
                }
                if (!effArgs.empty()) base.parts = effArgs;
                return base;
            }
            if (!args.empty()) base.parts = args;
        }
        // Slice A: an acknowledged alias carries its union acknowledgement
        // to plain uses (already on `base`), but an array of that alias
        // still needs the array category at this use site.
        if (arrayTypeDepth_ > 0) {
            requirePerfAckForExpandedType(base, nt.span,
                                          /*unwrapArrays*/ false, &nt.name);
        }
        return base;
    }
    // The built-in utility types (Partial / Required / Readonly / Pick /
    // Omit / Record). The placement after the user alias/interface/type-name
    // lookups above means a user-declared `Partial` etc. shadows the
    // builtin, as for every other name (and as `Record` already behaved).
    // Every utility resolves *structurally* to a plain `Type` - an object
    // shape (or, for the open `Record<string, V>` form, the canonical
    // `Map<string, V>` of docs/design/record-index-signatures.md) - so the
    // resolved type is published through the ordinary `resolveType` side
    // table and codegen needs no utility-specific lowering. Full design:
    // docs/design/utility-types.md.
    if (const std::optional<UtilityKind> uk = utilityKindOf(nt.name)) {
        const UtilityKind kind = *uk;
        const std::size_t want = utilityArity(kind);
        if (args.size() != want) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   std::string(utilityKindName(kind)) +
                       " requires exactly " + std::to_string(want) +
                       " type argument(s); got " +
                       std::to_string(args.size()));
            return Type::unknown();
        }
        // `Record` is the odd one out: its first argument is a *key* type,
        // not a source object type.
        if (kind == UtilityKind::Record) {
            const Type& keys = args[0];
            const Type& value = args[1];
            // Closed form: `Record<"a" | "b", V>` is the object shape with
            // exactly those fields, each of type V (TypeScript semantics).
            if (isClosedLiteralKeys(keys)) {
                std::vector<std::string> names;
                (void)utilityKeysOf(keys, names);
                std::vector<Field> fields;
                fields.reserve(names.size());
                for (const std::string& n : names) {
                    fields.push_back(Field{n, value, false});
                }
                return makeObjectType(std::move(fields), false, false, {});
            }
            // Open form: `Record<string, V>` canonicalizes to `Map<string,
            // V>` (see docs/design/record-index-signatures.md). Only a
            // string key is a record; a non-string key is the dynamic-key
            // dictionary CP3803 already bans for index signatures, and
            // `Map<K,V>` is its supported form. A type parameter / unknown
            // / error key is deferred (cascade suppression, as elsewhere
            // in this function) rather than diagnosed here.
            if (!isStringish(keys) && !keys.isUnknown() && !keys.isError() &&
                keys.kind != TypeKind::TypeParam) {
                report(diagcode::kIndexSignatureBanned, nt.span,
                       "Record<K, V> requires K to be string; use Map<K, V> for "
                       "non-string keys");
                return Type::unknown();
            }
            Type record(TypeKind::Class, "Map");
            record.parts = {Type::string(), value};
            return record;
        }
        // Partial / Required / Readonly / Pick / Omit over a source type.
        const Type source = args[0];
        std::vector<std::string> keys;
        if (kind == UtilityKind::Pick || kind == UtilityKind::Omit) {
            if (!utilityKeysOf(args[1], keys)) {
                report(diagcode::kTypeMismatch, nt.span,
                       std::string(utilityKindName(kind)) +
                           " keys must be string literal types (for example "
                           "\"a\" | \"b\")");
                return Type::unknown();
            }
        }
        // Applies the field transform to one (non-union) source type.
        // `transform` returns the resolved type for any source it can
        // enumerate; anything else falls through to the permissive cases
        // below. Class sources are enumerated from their member table
        // (instance members only; methods keep their function type).
        const auto transformFields = [&](std::vector<Field> fields) -> Type {
            switch (kind) {
                case UtilityKind::Partial:
                    for (Field& f : fields) f.optional = true;
                    return makeObjectType(std::move(fields), false, false, {});
                case UtilityKind::Required:
                    for (Field& f : fields) f.optional = false;
                    return makeObjectType(std::move(fields), false, false, {});
                case UtilityKind::Readonly: {
                    // Readonly keeps the same fields and optionality but is
                    // a *distinct* type from the mutable shape: the label
                    // carries an `$ro` prefix so `Type::operator==`
                    // distinguishes them while assignability (which walks
                    // the shape fields) treats them as mutually assignable,
                    // TypeScript-style. The readonly *write* rejection is a
                    // member-assignment concern; see the design doc §4.
                    std::string label = "$ro{";
                    for (const Field& f : fields) {
                        label += f.name;
                        label += f.optional ? "?" : "";
                        label += ':';
                        label += typeKey(f.type);
                        label += ',';
                    }
                    label += '}';
                    if (shapes_.find(label) == shapes_.end()) {
                        Shape s;
                        s.fields = fields;
                        shapes_.emplace(label, std::move(s));
                    }
                    return Type(TypeKind::Object, label);
                }
                case UtilityKind::Pick: {
                    std::vector<Field> kept;
                    for (const Field& f : fields) {
                        if (std::find(keys.begin(), keys.end(), f.name) !=
                            keys.end()) {
                            kept.push_back(f);
                        }
                    }
                    return makeObjectType(std::move(kept), false, false, {});
                }
                case UtilityKind::Omit: {
                    std::vector<Field> kept;
                    for (const Field& f : fields) {
                        if (std::find(keys.begin(), keys.end(), f.name) ==
                            keys.end()) {
                            kept.push_back(f);
                        }
                    }
                    return makeObjectType(std::move(kept), false, false, {});
                }
                case UtilityKind::Record:
                    break;  // handled above
            }
            return Type::unknown();
        };
        std::function<Type(const Type&)> apply =
            [&](const Type& src) -> Type {
            if (src.isUnion()) {
                std::vector<Type> members;
                members.reserve(src.parts.size());
                for (const Type& m : src.parts) members.push_back(apply(m));
                return Type::unionOf(std::move(members));
            }
            if (src.isNullable()) {
                const Type inner =
                    src.parts.empty() ? Type::unknown() : src.parts.front();
                return Type::nullable(apply(inner));
            }
            if (src.kind == TypeKind::TypeParam) {
                // A type parameter stands for its constraint: transform the
                // constraint when it is an enumerable shape, otherwise keep
                // the bare parameter (permissive, as elsewhere).
                if (!src.parts.empty()) {
                    const Type& c = src.parts.front();
                    if (Shape* cs = shapeOf(c)) {
                        if (!cs->open && !cs->tuple) {
                            return transformFields(cs->fields);
                        }
                    }
                }
                return src;
            }
            if (src.kind == TypeKind::Class) {
                if (const ClassInfo* ci = findClass(src.name)) {
                    std::vector<Field> fields;
                    for (const ClassMemberInfo& m : ci->members) {
                        if (m.isStatic) continue;
                        if (m.isMethod) {
                            fields.push_back(Field{m.name,
                                                   Type::function(m.sig.params,
                                                                  m.sig.ret),
                                                   m.optional});
                        } else {
                            // Instantiate the member type first, so
                            // `Partial<Box<number>>` sees `number`, not `T`.
                            const Type mt = src.parts.empty()
                                                ? m.type
                                                : substituteClassTypeParams(
                                                      m.type, *ci, src.parts);
                            fields.push_back(Field{m.name, mt, m.optional});
                        }
                    }
                    return transformFields(std::move(fields));
                }
                // Nominal class the unit does not know: no enumerable shape.
                return Type::unknown();
            }
            Shape* sh = shapeOf(src);
            if (sh != nullptr) {
                if (sh->tuple) {
                    // Tuple elements have no per-element optionality in the
                    // shape model, so Partial/Required/Readonly keep the
                    // tuple as-is (documented limitation); Pick/Omit over a
                    // tuple have no field set to select from.
                    if (kind == UtilityKind::Pick ||
                        kind == UtilityKind::Omit) {
                        return Type::unknown();
                    }
                    return src;
                }
                if (sh->open) {
                    // Open (ambient/computed) shapes accept any property:
                    // the member set is unchanged by Partial/Required/
                    // Readonly, and unknowable by Pick/Omit.
                    if (kind == UtilityKind::Pick ||
                        kind == UtilityKind::Omit) {
                        return Type::unknown();
                    }
                    return src;
                }
                return transformFields(sh->fields);
            }
            // Arrays, primitives and everything else pass through untouched:
            // `Partial<number>` is `number` in TypeScript too.
            return src;
        };
        return apply(source);
    }
    // The v0.2.6 built-in utilities (Parameters / ReturnType /
    // ConstructorParameters / InstanceType / Awaited). Like the six above,
    // they resolve structurally to a plain `Type` published through the
    // ordinary `resolveType` side table; nothing is emitted for them. A
    // union source distributes member-wise (TypeScript parity); a nullable
    // source wraps the distributed result.
    if (const std::optional<ClosedUtility> cu = closedUtilityOf(nt.name)) {
        const char* cname = closedUtilityName(*cu);
        if (args.size() != 1) {
            report(diagcode::kInvalidTypeArgument, nt.span,
                   std::string(cname) +
                       " requires exactly 1 type argument(s); got " +
                       std::to_string(args.size()));
            return Type::unknown();
        }
        const Type source = args.front();
        // Distribution over a union/nullable source. An error/unknown/
        // type-parameter member (a cascade artifact or an unresolved generic)
        // passes through untouched, as for the six built-ins above.
        const auto distribute = [&](std::function<Type(const Type&)> fn) {
            if (source.isUnion()) {
                std::vector<Type> members;
                members.reserve(source.parts.size());
                for (const Type& m : source.parts) members.push_back(fn(m));
                return Type::unionOf(std::move(members));
            }
            if (source.isNullable()) {
                const Type inner =
                    source.parts.empty() ? Type::unknown() : source.parts.front();
                return Type::nullable(fn(inner));
            }
            return fn(source);
        };
        const auto isCascade = [](const Type& s) {
            return s.isUnknown() || s.isError() || isAmbientType(s) ||
                   s.kind == TypeKind::TypeParam;
        };
        switch (*cu) {
            case ClosedUtility::Parameters:
            case ClosedUtility::ReturnType: {
                // `Type::function` carries the return type as the last part,
                // so the parameter list is every part before it. A nullary
                // function is `[returnType]` only, which yields the empty
                // tuple for Parameters.
                const bool wantsParams = *cu == ClosedUtility::Parameters;
                return distribute([&](const Type& src) -> Type {
                    if (isCascade(src)) return src;
                    if (src.kind != TypeKind::Function) {
                        report(diagcode::kUtilityNotFunction, nt.span,
                               std::string(cname) +
                                   " requires a closed function type; got '" +
                                   pretty(src) + "'");
                        return Type::unknown();
                    }
                    if (!wantsParams) {
                        return src.parts.empty() ? Type::unknown() : src.parts.back();
                    }
                    std::vector<Type> params = src.parts;
                    if (!params.empty()) params.pop_back();  // return type is last
                    return makeObjectType({}, false, true, std::move(params));
                });
            }
            case ClosedUtility::ConstructorParameters:
            case ClosedUtility::InstanceType: {
                const bool wantsParams = *cu == ClosedUtility::ConstructorParameters;
                return distribute([&](const Type& src) -> Type {
                    if (isCascade(src)) return src;
                    const ClassInfo* ci =
                        src.kind == TypeKind::Class ? findClass(src.name) : nullptr;
                    if (ci == nullptr) {
                        report(diagcode::kUtilityNotClass, nt.span,
                               std::string(cname) +
                                   " requires a closed class type; got '" +
                                   pretty(src) + "'");
                        return Type::unknown();
                    }
                    if (!wantsParams) {
                        // cp3 has no separate constructor-object type: the
                        // class type IS the instance type (it is nominal).
                        return src;
                    }
                    std::vector<Type> params = ci->ctorSig.params;
                    if (!src.parts.empty()) {
                        for (Type& p : params) {
                            p = substituteClassTypeParams(p, *ci, src.parts);
                        }
                    }
                    return makeObjectType({}, false, true, std::move(params));
                });
            }
            case ClosedUtility::Awaited:
                return distribute([&](const Type& src) -> Type {
                    if (isCascade(src)) return src;
                    Type cur = src;
                    for (int hops = 0; hops < 32; ++hops) {
                        if (!isPromiseType(cur) || cur.parts.empty()) break;
                        cur = cur.parts.front();
                    }
                    return cur;
                });
        }
        return Type::unknown();
    }
    // A non-TypeScript project also accepts its own plain value-type names:
    // `let a: i64 = 10;` (rust) or `let a: long long = 10;` (cpp). Unsupported
    // spellings (i128, long double, ...) get their precise diagnostic; a name
    // that is simply not native falls through to the ordinary undefined-type
    // error below.
    NativeNameResult native =
        resolvePlainNativeTypeName(nt.name);
    if (native.type) return *native.type;
    if (native.status == NativeNameStatus::Unsupported) {
        report(diagcode::kUnknownType, nt.span, native.error);
        return Type::unknown();
    }
    report(diagcode::kUndefinedType, nt.span,
           "cannot find type name '" + nt.name + "'");
    return Type::unknown();
}

Type Analyzer::resolveUnionType(UnionType& ut) {
    std::vector<Type> members;
    for (auto& t : ut.types) {
        if (t) members.push_back(resolveType(*t));
    }
    Type result = Type::unionOf(std::move(members));
    rejectNativeUnion(result, ut.span);
    return result;
}

Type Analyzer::resolveArrayType(ArrayType& at) {
    // Slice A: a union resolved as this (possibly nested) element is
    // gated as heterogeneous-array, not heterogeneous-union.
    ++arrayTypeDepth_;
    Type e = at.element ? resolveType(*at.element) : Type::unknown();
    --arrayTypeDepth_;
    Type arr = Type::array(e);
    // The array root carries the element union's acknowledgement marker
    // so downstream expanded-type checks can tell an acknowledged array
    // from a merely acknowledged element union (error recovery aside).
    if (e.isUnion() && e.perfAcked) arr.perfAcked = true;
    return arr;
}

Type Analyzer::resolveTupleType(TupleType& tt) {
    std::vector<Type> elems;
    for (auto& t : tt.elements) {
        if (t) elems.push_back(resolveType(*t));
    }
    return makeObjectType({}, false, true, std::move(elems));
}

Type Analyzer::resolveFunctionType(FunctionType& ft) {
    std::vector<Type> params;
    for (auto& p : ft.params) {
        if (!p) continue;
        resolveParamSig(*p, params);
    }
    Type ret = ft.returnType ? resolveType(*ft.returnType) : Type::unknown();
    return Type::function(std::move(params), ret);
}

Type Analyzer::resolveObjectType(ObjectType& ot) {
    std::vector<Field> fields;
    bool open = false;
    Type indexType;
    bool hasIndex = false;
    for (auto& m : ot.members) {
        if (!m) continue;
        if (m->kind == NodeKind::PropertySignature) {
            addPropertySignature(fields, open,
                                 static_cast<PropertySignature&>(*m));
        } else if (m->kind == NodeKind::MethodSignature) {
            addMethodSignature(fields, open, static_cast<MethodSignature&>(*m));
        } else if (m->kind == NodeKind::IndexSignature) {
            addIndexSignature(fields, indexType, hasIndex,
                              static_cast<IndexSignature&>(*m));
        }
    }
    return makeObjectType(std::move(fields), open, false, {},
                          std::move(indexType), hasIndex);
}

Type Analyzer::resolveLiteralType(LiteralType& lt) {
    switch (lt.literalKind) {
        case LiteralTypeKind::String:
            return Type::stringLiteral(lt.stringValue);
        case LiteralTypeKind::Number:
            return Type::numberLiteral(lt.numberValue, lt.numberRaw);
        case LiteralTypeKind::Bool:
            return Type::boolLiteral(lt.boolValue);
    }
    return Type::unknown();
}

void Analyzer::addIndexSignature(std::vector<Field>&, Type& indexType,
                                 bool& hasIndex, IndexSignature& is) {
    if (hasIndex) {
        report(diagcode::kDuplicateDeclaration, is.span,
               "at most one index signature per interface or object type");
        return;
    }
    Type vt = is.valueType ? resolveType(*is.valueType) : Type::unknown();
    indexType = std::move(vt);
    hasIndex = true;
}

void Analyzer::addPropertySignature(std::vector<Field>& fields, bool& open,
                                    PropertySignature& ps) {
    if (ps.computed) {
        report(diagcode::kIndexSignatureBanned, ps.span,
               "index-signature object types are not supported; use Map<K, V> "
               "instead");
        open = true;
        return;
    }
    std::string name = keyName(ps.key.get());
    if (name.empty()) {
        open = true;
        return;
    }
    Type ft = ps.type ? resolveType(*ps.type) : Type::unknown();
    publishDoc(ps.nodeId, ps.span);
    if (ps.key) setType(*ps.key, ft);
    fields.push_back(Field{name, ft, ps.optional});
}

void Analyzer::addMethodSignature(std::vector<Field>& fields, bool& open,
                                  MethodSignature& ms) {
    std::string name = keyName(ms.key.get());
    if (name.empty()) {
        open = true;
        return;
    }
    // A member's own type parameters are in scope while its parameters and
    // return type are resolved (v0.2.4, exported interfaces).
    TypeParamScope savedTypes;
    enterClassTypeParams(ms.typeParams, savedTypes);
    std::vector<Type> params;
    for (auto& p : ms.params) {
        if (!p) continue;
        resolveParamSig(*p, params);
    }
    Type ret = ms.returnType ? resolveType(*ms.returnType) : Type::unknown();
    leaveClassTypeParams(savedTypes);
    Type method = Type::function(std::move(params), ret);
    publishDoc(ms.nodeId, ms.span);
    if (ms.key) setType(*ms.key, method);
    fields.push_back(Field{name, std::move(method), ms.optional});
}

std::string Analyzer::keyName(Expr* key) const {
    if (!key) return {};
    if (key->kind == NodeKind::Identifier) {
        return static_cast<Identifier&>(*key).name;
    }
    if (key->kind == NodeKind::StringLiteral) {
        return static_cast<StringLiteral&>(*key).value;
    }
    if (key->kind == NodeKind::NumberLiteral) {
        return static_cast<NumberLiteral&>(*key).raw;
    }
    return {};
}

void Analyzer::resolveParamSig(Parameter& p, std::vector<Type>& out) {
    if (p.type) {
        out.push_back(resolveType(*p.type));
    } else {
        out.push_back(Type::unknown());
    }
}

Type Analyzer::nullableIf(bool cond, const Type& t) {
    if (!cond) return t;
    if (hasNullish(t)) return t;
    return unify(t, Type::undefined());
}

Type Analyzer::withoutMember(const Type& t, const Type& remove) {
    if (!t.isUnion() && !t.isNullable()) return t;
    std::vector<Type> keep;
    for (const Type& m : t.parts) {
        if (m == remove) continue;
        keep.push_back(m);
    }
    if (keep.empty()) return Type::unknown();
    return Type::unionOf(std::move(keep));
}

// Slice A: `typeof` answers are exact kind names, never generic
// families. A native part matches only its width id; the f64/string/bool
// primitives match only their own names; null/undefined match only
// themselves ("object" no longer matches a null part). Enum parts match
// "object": Type carries no backing width for an enum (only the
// analyzer's stringBacked flag, with no width), so the width-exact
// fallback is the documented object spelling. Class/array/object
// references match only "object"; functions only "function". A literal
// part matches its base primitive's exact name. A type parameter keeps
// the permissive object answer (its runtime kind is unconstrained here).
bool memberMatchesTypeof(const Type& m, std::string_view kind) {
    switch (m.kind) {
        case TypeKind::Native:
            return kind == m.name;
        case TypeKind::F64:
            return kind == "f64";
        case TypeKind::String:
            return kind == "string";
        case TypeKind::Boolean:
            return kind == "bool";
        case TypeKind::Null:
            return kind == "null";
        case TypeKind::Undefined:
        case TypeKind::Void:
            return kind == "undefined";
        case TypeKind::Function:
            return kind == "function";
        case TypeKind::Literal:
            if (m.literalBase == TypeKind::String) return kind == "string";
            if (m.literalBase == TypeKind::F64) return kind == "f64";
            if (m.literalBase == TypeKind::Boolean) return kind == "bool";
            return false;
        case TypeKind::Object:
        case TypeKind::Array:
        case TypeKind::Class:
        case TypeKind::Enum:
        case TypeKind::TypeParam:
            return kind == "object";
        default:
            return false;
    }
}

// `x` under `typeof x <kind>` for a union `t`: the arm whose guard passes
// keeps exactly the members whose family the tag selects; the other arm
// keeps the complement. A non-union `t` is returned as-is: a single-typed
// value is never split by the branch (the impossible arm would just cascade
// `unknown` into live code).
Type Analyzer::selectUnionByTypeof(const Type& t, std::string_view kind,
                                   bool matching) {
    if (!t.isUnion() && !t.isNullable()) return t;
    std::vector<Type> keep;
    // A Nullable inner also stands for its two nullish flavors, so a
    // `typeof x === "undefined"` guard on an optional keeps `undefined`
    // instead of collapsing the arm to unknown.
    std::vector<Type> members = t.parts;
    if (t.isNullable()) {
        members.push_back(Type::nullType());
        members.push_back(Type::undefined());
    }
    for (const Type& m : members) {
        if (matching == memberMatchesTypeof(m, kind)) keep.push_back(m);
    }
    if (keep.empty()) return Type::unknown();
    return Type::unionOf(std::move(keep));
}

Type Analyzer::selectByTypeof(const Type& t, std::string_view kind,
                              bool inverted) {
    auto match = [&](const Type& m) {
        const bool matches = memberMatchesTypeof(m, kind);
        return inverted ? !matches : matches;
    };
    if (!t.isUnion() && !t.isNullable()) {
        if (t.isNullish() || t.isError()) return t;
        return match(t) ? t : Type::unknown();
    }
    std::vector<Type> keep;
    for (const Type& m : t.parts) {
        if (m.isNullish()) continue;
        if (match(m)) keep.push_back(m);
    }
    if (keep.empty()) return Type::unknown();
    return Type::unionOf(std::move(keep));
}

// =============================================================================
// Closed-world type queries (v0.2.6): `typeof <entity>`, `keyof T`, `T[K]`
// =============================================================================
// `keyof` and indexed access resolve only on statically closed shapes (an
// interface, class, type alias, exact object literal, or an enum member set).
// Anything else (`object`, `unknown`, an ambient shape, an open index
// signature, a tuple, a nominal class the unit does not know) is rejected
// with a diagnostic whose message contains "closed". Tuples and index
// signatures are deliberately outside the closed set.

namespace {

// The union of the string literal member-name types `names` spells. Empty
// names collapse to `never` (an empty closed shape has no keys).
Type stringLiteralUnion(const std::vector<std::string>& names) {
    std::vector<Type> lits;
    lits.reserve(names.size());
    for (const std::string& n : names) lits.push_back(Type::stringLiteral(n));
    return Type::unionOf(std::move(lits));
}

std::string joinedKeyList(const std::vector<Field>& members, std::size_t limit) {
    std::string out;
    const std::size_t n = members.size() < limit ? members.size() : limit;
    for (std::size_t i = 0; i < n; ++i) {
        if (i != 0) out += " | ";
        out += members[i].name;
    }
    if (members.size() > limit) out += " | ...";
    return out;
}

}  // namespace

// The member set of a statically closed shape, in declaration order (D44).
// See the section comment above. Type parameters stand for their `extends`
// constraint when one is present.
bool Analyzer::closedMembersOf(const Type& t, std::vector<Field>& out,
                               unsigned depth) {
    if (depth > 8) return false;
    if (t.kind == TypeKind::Object) {
        Shape* sh = shapeOf(t);
        if (sh == nullptr || sh->open || sh->tuple || sh->hasIndex) {
            return false;
        }
        out = sh->fields;
        return true;
    }
    if (t.kind == TypeKind::Class) {
        const ClassInfo* ci = findClass(t.name);
        if (ci == nullptr) return false;
        std::vector<Field> fields;
        for (const ClassMemberInfo& m : ci->members) {
            if (m.isStatic) continue;
            if (m.isMethod) {
                fields.push_back(Field{m.name,
                                       Type::function(m.sig.params, m.sig.ret),
                                       m.optional});
            } else {
                const Type mt =
                    t.parts.empty()
                        ? m.type
                        : substituteClassTypeParams(m.type, *ci, t.parts);
                fields.push_back(Field{m.name, mt, m.optional});
            }
        }
        // Declaration order, first occurrence wins (a cp3 class has at most
        // one member per name).
        for (const Field& f : fields) {
            if (!hasFieldNamed(out, f.name)) out.push_back(f);
        }
        return true;
    }
    if (t.kind == TypeKind::Enum) {
        const auto it = enums_.find(t.name);
        if (it == enums_.end()) return false;
        const Type enumType = Type::named(TypeKind::Enum, t.name);
        for (const EnumMemberInfo& m : it->second.members) {
            out.push_back(Field{m.name, enumType, false});
        }
        return true;
    }
    if (t.kind == TypeKind::TypeParam) {
        if (t.parts.empty()) return false;
        return closedMembersOf(t.parts.front(), out, depth + 1);
    }
    if (t.isNullable() && !t.parts.empty()) {
        return closedMembersOf(t.parts.front(), out, depth + 1);
    }
    return false;
}

// `keyof T` on one (stripped, non-union) member type: the union of the
// member-name literal types, or an error type when the shape is not closed.
Type Analyzer::closedKeyUnion(const Type& t, const SourceSpan& span,
                              unsigned depth) {
    const Type stripped = stripNullish(t);
    if (stripped.isUnion()) {
        // keyof (A | B) is the keys EVERY member has (TypeScript semantics),
        // preserving the surviving accumulated order (D44 insertion order).
        std::vector<std::string> acc;
        bool first = true;
        for (const Type& m : stripped.parts) {
            std::vector<Field> members;
            if (!closedMembersOf(m, members, depth + 1)) {
                report(diagcode::kKeyofOpenWorld, span,
                       "keyof requires a statically closed shape (an interface, "
                       "class, type alias or object literal type); '" +
                           pretty(m) + "' is not closed for keyof");
                return Type::error();
            }
            std::vector<std::string> names;
            names.reserve(members.size());
            for (const Field& f : members) names.push_back(f.name);
            if (first) {
                acc = std::move(names);
                first = false;
                continue;
            }
            std::unordered_set<std::string> other(names.begin(), names.end());
            std::vector<std::string> keep;
            for (const std::string& n : acc) {
                if (other.count(n) != 0) keep.push_back(n);
            }
            acc = std::move(keep);
        }
        return stringLiteralUnion(acc);
    }
    std::vector<Field> members;
    if (!closedMembersOf(stripped, members, depth)) {
        report(diagcode::kKeyofOpenWorld, span,
               "keyof requires a statically closed shape (an interface, class, "
               "type alias or object literal type); '" +
                   pretty(stripped) + "' is not closed for keyof");
        return Type::error();
    }
    std::vector<std::string> names;
    names.reserve(members.size());
    for (const Field& f : members) names.push_back(f.name);
    return stringLiteralUnion(names);
}

// `T[K]` on one closed member set: select `members` whose name is in
// `keyLits` (the order of K's literals) and union their types.
Type Analyzer::selectIndexedMembers(const std::vector<Field>& members,
                                    const std::vector<std::string>& keyLits,
                                    const Type& object, const SourceSpan& span) {
    std::vector<Type> selected;
    selected.reserve(keyLits.size());
    for (const std::string& k : keyLits) {
        const Field* match = nullptr;
        for (const Field& f : members) {
            if (f.name == k) {
                match = &f;
                break;
            }
        }
        if (match == nullptr) {
            report(diagcode::kIndexedAccessKey, span,
                   "indexed access key '" + k + "' is not a subtype of keyof '" +
                       pretty(object) + "' (the closed keys are: " +
                       joinedKeyList(members, 12) + ")");
            return Type::error();
        }
        selected.push_back(match->type);
    }
    return Type::unionOf(std::move(selected));
}

// `typeof <entity>` in type position (v0.2.6): the compile-time type of the
// value. A const binding with a literal initializer keeps the literal type;
// every other expression resolves to its inferred type (literals are
// preserved, bindings are widened per D51). No C++ is emitted for the query.
Type Analyzer::resolveTypeofType(TypeofType& tt) {
    const auto cached = typeQueryCache_.find(tt.nodeId);
    if (cached != typeQueryCache_.end()) return cached->second;
    Type result = Type::error();
    if (tt.operand) {
        if (tt.operand->kind == NodeKind::Identifier) {
            auto& id = static_cast<Identifier&>(*tt.operand);
            Binding b;
            if (lookup(id.name, b)) {
                const auto it = constLiteralTypes_.find(b.declNodeId);
                result = it != constLiteralTypes_.end() ? it->second : b.type;
            } else {
                reportUndefinedName(id.span, id.name);
            }
        } else {
            result = inferExpr(*tt.operand);
        }
    }
    typeQueryCache_.emplace(tt.nodeId, result);
    return result;
}

// `keyof T` in type position (v0.2.6): the union of the string literal types
// of the keys of a statically closed shape.
Type Analyzer::resolveKeyofType(KeyofType& kt) {
    const auto cached = typeQueryCache_.find(kt.nodeId);
    if (cached != typeQueryCache_.end()) return cached->second;
    const Type src = kt.operand ? resolveType(*kt.operand) : Type::error();
    // Void is already diagnosed at its resolution site (it is the banned
    // spelling that resolves to `undefined`); piling a second error on top is
    // noise.
    Type result = (src.isError() || src.isVoid()) ? Type::error()
                                                  : closedKeyUnion(src, kt.span);
    typeQueryCache_.emplace(kt.nodeId, result);
    return result;
}

// `T[K]` in type position (v0.2.6): the property type(s) of T selected by K.
// K must be a subtype of keyof T; the nullish members of a nullable source
// contribute nothing. Unions in the OBJECT distribute (TypeScript parity);
// unions in K keep their own order (D44).
Type Analyzer::resolveIndexedAccessType(IndexedAccessType& ia) {
    const auto cached = typeQueryCache_.find(ia.nodeId);
    if (cached != typeQueryCache_.end()) return cached->second;
    const SourceSpan span = ia.span;
    Type result = Type::error();
    const Type obj = ia.object ? resolveType(*ia.object) : Type::error();
    const Type key = ia.index ? resolveType(*ia.index) : Type::error();
    if (!obj.isError() && !key.isError() && !obj.isVoid()) {
        std::vector<std::string> keyLits;
        if (!utilityKeysOf(key, keyLits)) {
            // A cascade artifact (unknown/error/type parameter) defers
            // silently; anything else is a key that is not a subtype of
            // keyof T.
            if (!key.isUnknown() && !key.isError() &&
                key.kind != TypeKind::TypeParam) {
                report(diagcode::kIndexedAccessKey, span,
                       "indexed access key '" + pretty(key) +
                           "' is not a subtype of keyof '" + pretty(obj) + "'");
            }
        } else {
            const Type stripped = stripNullish(obj);
            if (stripped.isUnion()) {
                std::vector<Type> parts;
                parts.reserve(stripped.parts.size());
                bool failed = false;
                for (const Type& m : stripped.parts) {
                    std::vector<Field> members;
                    if (!closedMembersOf(m, members)) {
                        report(diagcode::kIndexedAccessOpenWorld, span,
                               "indexed access requires a statically closed "
                               "shape (an interface, class, type alias or "
                               "object literal type); '" +
                                   pretty(m) +
                                   "' is not closed for indexed access");
                        failed = true;
                        break;
                    }
                    parts.push_back(
                        selectIndexedMembers(members, keyLits, m, span));
                }
                for (const Type& p : parts) {
                    if (p.isError()) failed = true;
                }
                if (!failed) result = Type::unionOf(std::move(parts));
            } else {
                std::vector<Field> members;
                if (closedMembersOf(stripped, members)) {
                    result = selectIndexedMembers(members, keyLits, stripped,
                                                  span);
                } else {
                    report(diagcode::kIndexedAccessOpenWorld, span,
                           "indexed access requires a statically closed shape "
                           "(an interface, class, type alias or object literal "
                           "type); '" +
                               pretty(stripped) +
                               "' is not closed for indexed access");
                }
            }
        }
    }
    typeQueryCache_.emplace(ia.nodeId, result);
    return result;
}

}  // namespace cp3
