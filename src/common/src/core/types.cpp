// =============================================================================
// cp3/types.cpp - the cp3 value-type model (see cp3/types.hpp).
//
// Only the primitive rules are load-bearing in M1; the compound-kind branches
// below are shape-frozen and honest, not complete.
// =============================================================================
#include "cp3/core/types.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

#include "cp3/host/native_types.hpp"

namespace cp3 {
namespace {

// Append `t` to `out` unless an equal member is already present.
void addUnique(std::vector<Type>& out, const Type& t) {
    for (const Type& existing : out) {
        if (existing == t) {
            return;
        }
    }
    out.push_back(t);
}

// True when `t` is a Union/Nullable container whose members should be spliced
// into a surrounding Union.
bool isJoinContainer(const Type& t) noexcept {
    return t.kind == TypeKind::Union || t.kind == TypeKind::Nullable;
}

// True when a container type admits the `null` / `undefined` values
// (Nullable, a union containing a nullish member, or a bare nullish type).
bool acceptsNullish(const Type& t) noexcept {
    if (t.isNullish() || t.isNullable()) {
        return true;
    }
    if (t.isUnion()) {
        for (const Type& member : t.parts) {
            if (member.isNullish()) {
                return true;
            }
        }
    }
    return false;
}

// Format a finite double for a diagnostic without depending on the runtime's
// ECMAScript formatter (that lives in cp3/core/runtime.hpp). Diagnostics are
// best-effort; %g keeps it short and stable.
std::string formatDouble(double value) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%g", value);
    return std::string(buf);
}

// Native numeric conversions (v0.3.0 §3.3): there are NO implicit numeric
// conversions in native mode. A native value is assignable only to its own
// type; an integral literal still adopts the declared native target by range
// (the same predicate `defaultLiteralType` applies). A native value never
// flows into `number` (or out of it) implicitly - use `parseTo<T>(x)`.
std::optional<bool> nativeAssignable(const Type& from, const Type& to) {
    if (to.kind == TypeKind::Native) {
        if (from.isLiteral() && from.literalBase == TypeKind::F64) {
            return nativeCanRepresentLiteral(to, from);
        }
        return from.kind == TypeKind::Native && from.name == to.name;
    }
    if (from.kind == TypeKind::Native) {
        return false;  // no implicit native -> number widening
    }
    return std::nullopt;
}

}  // namespace

const char* typeKindName(TypeKind kind) noexcept {
    switch (kind) {
        case TypeKind::Error: return "error";
        case TypeKind::Unknown: return "unknown";
        case TypeKind::F64: return "f64";
        case TypeKind::String: return "string";
        case TypeKind::Boolean: return "bool";
        case TypeKind::Undefined: return "undefined";
        case TypeKind::Null: return "null";
        case TypeKind::Void: return "void";
        case TypeKind::Array: return "array";
        case TypeKind::Function: return "function";
        case TypeKind::Object: return "object";
        case TypeKind::Class: return "class";
        case TypeKind::Enum: return "enum";
        case TypeKind::Union: return "union";
        case TypeKind::Nullable: return "nullable";
        case TypeKind::TypeParam: return "typeparam";
        case TypeKind::Literal: return "literal";
        case TypeKind::Native: return "native";
    }
    return "unknown";
}

// --- primitive constructors --------------------------------------------------

Type Type::error() { return Type(TypeKind::Error); }
Type Type::unknown() { return Type(TypeKind::Unknown); }
Type Type::f64() { return Type(TypeKind::F64); }
Type Type::string() { return Type(TypeKind::String); }
Type Type::boolean() { return Type(TypeKind::Boolean); }
Type Type::undefined() { return Type(TypeKind::Undefined); }
Type Type::nullType() { return Type(TypeKind::Null); }
Type Type::voidType() { return Type(TypeKind::Void); }
Type Type::native(std::string id) { return Type(TypeKind::Native, std::move(id)); }

// --- literal constructors ----------------------------------------------------

Type Type::numberLiteral(double value) {
    return numberLiteral(value, std::string());
}

Type Type::numberLiteral(double value, std::string raw) {
    Type t(TypeKind::Literal);
    t.literalBase = TypeKind::F64;
    t.numberValue = value;
    t.numberRaw = std::move(raw);
    return t;
}

Type Type::stringLiteral(std::string value) {
    Type t(TypeKind::Literal);
    t.literalBase = TypeKind::String;
    t.stringValue = std::move(value);
    return t;
}

Type Type::boolLiteral(bool value) {
    Type t(TypeKind::Literal);
    t.literalBase = TypeKind::Boolean;
    t.boolValue = value;
    return t;
}

// --- compound constructors ---------------------------------------------------

Type Type::array(Type element) {
    Type t(TypeKind::Array);
    t.parts.push_back(std::move(element));
    return t;
}

Type Type::function(std::vector<Type> params, Type returnType) {
    Type t(TypeKind::Function);
    t.parts = std::move(params);
    t.parts.push_back(std::move(returnType));
    return t;
}

Type Type::unionOf(std::vector<Type> members) {
    // Flatten and de-duplicate so structurally equal unions compare equal.
    std::vector<Type> flat;
    // Slice A acknowledgement propagation: the flattened union is acked
    // only when every Union-kind input being spliced in was acked
    // (non-union inputs are ignored; a fresh union of non-union inputs
    // stays unacked until a gate marks it).
    bool sawUnionInput = false;
    bool unionInputsAcked = true;
    for (const Type& m : members) {
        if (m.kind == TypeKind::Union) {
            sawUnionInput = true;
            unionInputsAcked = unionInputsAcked && m.perfAcked;
        }
        if (isJoinContainer(m)) {
            for (const Type& inner : m.parts) {
                addUnique(flat, inner);
            }
        } else {
            addUnique(flat, m);
        }
    }
    if (flat.size() == 1) {
        return flat.front();
    }
    Type t(TypeKind::Union);
    t.parts = std::move(flat);
    if (sawUnionInput) t.perfAcked = unionInputsAcked;
    return t;
}

Type Type::nullable(Type inner) {
    Type t(TypeKind::Nullable);
    t.parts.push_back(std::move(inner));
    return t;
}

Type Type::named(TypeKind kind, std::string name) {
    Type t(kind);
    t.name = std::move(name);
    return t;
}

// --- predicates / accessors --------------------------------------------------

Type Type::literalBaseType() const {
    if (kind != TypeKind::Literal) {
        return *this;
    }
    switch (literalBase) {
        case TypeKind::F64: return Type::f64();
        case TypeKind::String: return Type::string();
        case TypeKind::Boolean: return Type::boolean();
        default: return Type::unknown();
    }
}

// Number literals compare as exact integers when both spellings parse
// (`2` vs `0x2` vs `1_0` reduce to one integer), falling back to the
// double value otherwise (`2` vs `2.0` vs `1e0`). The exact-integer
// comparison keeps distinct 64-bit twins (18446744073709551615 vs
// 18446744073709551614) from collapsing, unlike a bare double compare.
bool numberLiteralEquals(const Type& a, const Type& b) {
    bool aNeg = false;
    bool bNeg = false;
    unsigned __int128 aMag = 0;
    unsigned __int128 bMag = 0;
    const bool aExact = parseExactIntegerLiteral(a.numberRaw, aNeg, aMag);
    const bool bExact = parseExactIntegerLiteral(b.numberRaw, bNeg, bMag);
    if (aExact && bExact) {
        return aNeg == bNeg && aMag == bMag;
    }
    return a.numberValue == b.numberValue;
}

bool operator==(const Type& a, const Type& b) noexcept {
    if (a.kind == TypeKind::Literal && b.kind == TypeKind::Literal &&
        a.literalBase == TypeKind::F64 && b.literalBase == TypeKind::F64) {
        return a.parts == b.parts && a.name == b.name && a.kind == b.kind &&
               numberLiteralEquals(a, b);
    }
    return a.kind == b.kind && a.parts == b.parts && a.name == b.name &&
           a.literalBase == b.literalBase && a.numberValue == b.numberValue &&
           // The exact source spelling distinguishes two 64-bit literals
           // whose `double` values rounded together (18446744073709551615 vs
           // 18446744073709551614); union de-duplication must not collapse them.
           a.numberRaw == b.numberRaw &&
           a.stringValue == b.stringValue && a.boolValue == b.boolValue;
}

bool isPrimitive(const Type& t) noexcept {
    switch (t.kind) {
        case TypeKind::F64:
        case TypeKind::String:
        case TypeKind::Boolean:
        case TypeKind::Undefined:
        case TypeKind::Null:
        case TypeKind::Native:
            return true;
        default:
            return false;
    }
}

// --- describe -----------------------------------------------------------------

namespace {

// `(P0, P1, ...) => R`: the parameters are every part but the last; the last
// part (if any) is the return type.
std::string describeFunction(const Type& t) {
    std::string out = "(";
    if (t.parts.size() >= 2) {
        const std::size_t params = t.parts.size() - 1;
        for (std::size_t i = 0; i < params; ++i) {
            if (i != 0) out += ", ";
            out += describe(t.parts[i]);
        }
    }
    out += ") => ";
    out += t.parts.empty() ? "unknown" : describe(t.parts.back());
    return out;
}

// `A | B | ...`; an empty union is the bottom type `never`.
std::string describeUnion(const Type& t) {
    if (t.parts.empty()) return "never";
    std::string out;
    for (std::size_t i = 0; i < t.parts.size(); ++i) {
        if (i != 0) out += " | ";
        out += describe(t.parts[i]);
    }
    return out;
}

}  // namespace

std::string describe(const Type& t) {
    switch (t.kind) {
        case TypeKind::String:
            return "string";
        case TypeKind::Array:
            return t.parts.empty() ? "array" : describe(t.parts.front()) + "[]";
        case TypeKind::Function:
            return describeFunction(t);
        case TypeKind::Union:
            return describeUnion(t);
        case TypeKind::Nullable: {
            std::string out = t.parts.empty() ? "unknown" : describe(t.parts.front());
            out += " | null | undefined";
            return out;
        }
        case TypeKind::Object:
        case TypeKind::Class:
        case TypeKind::Enum:
        case TypeKind::TypeParam:
            return t.name.empty() ? std::string(typeKindName(t.kind)) : t.name;
        case TypeKind::Native:
            return t.name.empty() ? std::string("native") : t.name;
        case TypeKind::Literal:
            switch (t.literalBase) {
                case TypeKind::F64: return formatDouble(t.numberValue);
                case TypeKind::String: return "\"" + t.stringValue + "\"";
                case TypeKind::Boolean: return t.boolValue ? "true" : "false";
                default: return "literal";
            }
        default:
            return typeKindName(t.kind);
    }
}

// --- assignability ------------------------------------------------------------

bool isAssignable(const Type& from, const Type& to) {
    // Error / Unknown: permissive so one mistake does not cascade.
    if (from.isError() || to.isError()) {
        return true;
    }
    if (from.isUnknown() || to.isUnknown()) {
        return true;
    }
    if (from == to) {
        return true;
    }
    if (from.isString() && to.isString()) return true;

    // Native numeric conversions (D65).
    if (auto native = nativeAssignable(from, to)) return *native;

    // A literal is assignable exactly when its base primitive is.
    if (from.isLiteral()) {
        return isAssignable(from.literalBaseType(), to);
    }
    if (to.isLiteral()) {
        // Only the exact literal (handled by operator== above) matches.
        return false;
    }

    // Narrowing out of a union / nullable: every member must fit. This is
    // checked before widening so union-to-union is decided member-wise.
    if (from.isUnion()) {
        for (const Type& member : from.parts) {
            if (!isAssignable(member, to)) {
                return false;
            }
        }
        return true;
    }
    if (from.isNullable()) {
        // null | undefined are only assignable to a container that admits them.
        if (!acceptsNullish(to)) {
            return false;
        }
        for (const Type& member : from.parts) {
            if (!isAssignable(member, to)) {
                return false;
            }
        }
        return true;
    }

    // Widening into a union / nullable container.
    if (to.isUnion()) {
        for (const Type& member : to.parts) {
            if (isAssignable(from, member)) {
                return true;
            }
        }
        return false;
    }
    if (to.isNullable()) {
        if (from.isNullish()) {
            return true;
        }
        for (const Type& member : to.parts) {
            if (isAssignable(from, member)) {
                return true;
            }
        }
        return false;
    }

    // Every remaining kind (primitives with different kinds, structural
    // objects, classes, enums, generics) matches only itself - which the
    // `from == to` check above already covered. Stay honest: no claim of
    // compatibility for deferred kinds.
    return false;
}

// --- unification --------------------------------------------------------------

Type unify(const Type& a, const Type& b) {
    if (a == b) {
        return a;
    }
    if (a.isError()) {
        return b;
    }
    if (b.isError()) {
        return a;
    }
    if (a.isUnknown()) {
        return b;
    }
    if (b.isUnknown()) {
        return a;
    }
    if (a.isVoid() || b.isVoid()) {
        return Type::voidType();
    }
    if (a.isString() && b.isString()) return Type::string();

    // Native numeric joins (v0.3.0 §3.3): there are no implicit conversions, so
    // two different native types have no common type (the result is `error`,
    // which sema pairs with the CP3411 diagnostic at the operator /
    // assignment site). An integral literal that fits keeps the native type; a
    // native joined with `number` (f64) is likewise an error - convert
    // explicitly with `parseTo`.
    if (a.kind == TypeKind::Native || b.kind == TypeKind::Native) {
        if (a.kind == TypeKind::Native && b.kind == TypeKind::Native) {
            if (a.name == b.name) return a;
            return Type::error();
        }
        const Type& nativeType = a.kind == TypeKind::Native ? a : b;
        const Type& other = a.kind == TypeKind::Native ? b : a;
        if (other.isLiteral() && other.literalBase == TypeKind::F64) {
            // The exact-spelling overload: 18446744073709551615 fits u64 even
            // though its double rounds up to 2^64; the double-only check
            // would widen it to number and lose the native type.
            if (nativeCanRepresentLiteral(nativeType, other)) {
                return nativeType;
            }
            return Type::error();
        }
        return Type::error();
    }

    // A literal expression widens to its base primitive when unified.
    if (a.isLiteral()) {
        return unify(a.literalBaseType(), b);
    }
    if (b.isLiteral()) {
        return unify(a, b.literalBaseType());
    }

    // nullish joins collapse to the Nullable shorthand (T | null | undefined).
    if (a.isNullish() && b.isNullish()) {
        return Type::unionOf({a, b});
    }
    if (a.isNullish()) {
        return Type::nullable(b);
    }
    if (b.isNullish()) {
        return Type::nullable(a);
    }

    std::vector<Type> members;
    auto addMembers = [&members](const Type& t) {
        if (t.isUnion() || t.isNullable()) {
            for (const Type& part : t.parts) {
                addUnique(members, part);
            }
        } else {
            addUnique(members, t);
        }
    };
    addMembers(a);
    addMembers(b);

    if (members.size() == 1) {
        return members.front();
    }
    return Type::unionOf(std::move(members));
}

}  // namespace cp3
