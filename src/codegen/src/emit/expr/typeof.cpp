// =============================================================================
// src/codegen/src/emit/typeof.cpp - `typeof` lowering (STYLE.md §8).
//
// A `typeof` over a primitive value is a compile-time string; a primitive
// union reports the held alternative, and a nullish option inspects its slot
// (the empty flavor is "null" for the null slot, "undefined" otherwise).
//
// The GLOBAL correction fixes the exact names: native widths spell
// themselves ("i8" .. "u128", "isize"/"usize"), `number`/`f64` is "f64",
// "f32" is "f32", `string` is "string", `boolean`/`bool` is "bool", `null`
// is "null", `undefined`/`void` is "undefined". A reference-like value (an
// object shape, an array, a typed view, a class instance, a Map/Set, a
// promise) is "object"; a callable is "function"; an enum answers by its
// backing kind (string-backed "string", a native backing's own width, and
// the cp3 `number` backing "f64" otherwise). A value whose type is not
// statically known (an unknown value, a type parameter) reports a type
// error at the use site instead of silently answering "undefined".
// =============================================================================
#include "detail/generator/generator.h"

#include <functional>
#include <optional>
#include <string>

#include "cp3/host/native_types.hpp"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

// The exact native name of a Shape::Native value (its canonical width id),
// or "f64" when the classified type carries no known width.
std::string nativeTypeofName(const CppInfo& ci) {
    if (ci.type.kind == TypeKind::Native && nativeById(ci.type.name) != nullptr) {
        return ci.type.name;
    }
    return "f64";
}

// The default width of an integer literal type (the widening ladder
// i32 -> i64 -> u64 -> i128 -> u128 over the exact source spelling), or ""
// when `t` is not an integer literal with an exact spelling (a fractional
// or exponent spelling stays cp3 `number`).
std::string integerLiteralTypeofName(const Type& t) {
    if (!t.isLiteral() || t.literalBase != TypeKind::F64 ||
        t.numberRaw.empty()) {
        return std::string();
    }
    bool negative = false;
    unsigned __int128 magnitude = 0;
    if (!parseExactIntegerLiteral(t.numberRaw, negative, magnitude)) {
        return std::string();
    }
    static const char* const kWiden[] = {"i32", "i64", "u64", "i128", "u128"};
    for (const char* id : kWiden) {
        if (nativeCanRepresentLiteral(Type::native(id), t)) return id;
    }
    return std::string();
}

// The typeof answer of an integer-literal operand tree: a concrete native
// type, an integer literal, or a unary/binary combination of them whose
// leaves share one default width (so `1 + 1` and `-5` answer "i32").
// std::nullopt when any leaf is none of those or the widths disagree; the
// caller then falls back to the generic shape answer.
std::optional<std::string> integerLiteralTypeof(
    const std::function<Type(const Expr&)>& effectiveTypeOf,
    const Expr& e) {
    const Type t = effectiveTypeOf(e);
    if (t.kind == TypeKind::Native && nativeById(t.name) != nullptr) {
        return t.name;
    }
    if (const std::string width = integerLiteralTypeofName(t);
        !width.empty()) {
        return width;
    }
    if (e.kind == NodeKind::NumberLiteral) {
        const auto& n = static_cast<const NumberLiteral&>(e);
        const std::string width = integerLiteralTypeofName(
            Type::numberLiteral(n.value, n.raw));
        if (!width.empty()) return width;
        return std::nullopt;
    }
    if (e.kind == NodeKind::UnaryExpr) {
        const auto& u = static_cast<const UnaryExpr&>(e);
        if (u.operand &&
            (u.op == UnaryOp::Negate || u.op == UnaryOp::Plus ||
             u.op == UnaryOp::BitNot)) {
            return integerLiteralTypeof(effectiveTypeOf, *u.operand);
        }
        return std::nullopt;
    }
    if (e.kind == NodeKind::BinaryExpr) {
        const auto& b = static_cast<const BinaryExpr&>(e);
        switch (b.op) {
            case BinaryOp::Add:
            case BinaryOp::Subtract:
            case BinaryOp::Multiply:
            case BinaryOp::Divide:
            case BinaryOp::Modulo:
            case BinaryOp::BitAnd:
            case BinaryOp::BitOr:
            case BinaryOp::BitXor:
            case BinaryOp::ShiftLeft:
            case BinaryOp::ShiftRight:
                break;
            default:
                return std::nullopt;
        }
        if (!b.left || !b.right) return std::nullopt;
        const auto left = integerLiteralTypeof(effectiveTypeOf, *b.left);
        const auto right = integerLiteralTypeof(effectiveTypeOf, *b.right);
        if (left && right && *left == *right) return left;
    }
    return std::nullopt;
}

// The GLOBAL-correction answer of a value shape ("" when the shape has no
// static answer: an unknown value, a type parameter, a value union).
std::string typeofShape(const CppInfo& ci) {
    switch (ci.shape) {
        case Shape::Number: return "f64";
        case Shape::Native: return nativeTypeofName(ci);
        case Shape::String: return "string";
        case Shape::Bool: return "bool";
        case Shape::Undefined:
        case Shape::Void: return "undefined";
        case Shape::Null: return "null";
        // The reference-like shapes: an object shape, a regular array, a typed
        // view, a buffer, a DataView, a Map/Set, a promise, an EventEmitter
        // and a user class instance.
        case Shape::Object:
        case Shape::Array:
        case Shape::TypedArray:
        case Shape::ArrayBuffer:
        case Shape::DataView:
        case Shape::Collections:
        case Shape::Buffer:
        case Shape::Promise:
        case Shape::EventEmitter:
        case Shape::ClassRef: return "object";
        case Shape::Function:
        case Shape::Listener: return "function";
        default: return std::string();
    }
}

}  // namespace

// The answer of a nullish option: the empty slot is `null` ("null") or
// `undefined`, and the held value answers by its own type. A union inside
// the option is asked at runtime (it may hold different alternatives); every
// other held value answers by its static type.
std::string Generator::emitTypeofOption(const UnaryExpr& u, const CppInfo& ci) {
    // The held C++ value for a nullish outer that wraps a mixed scalar union
    // is the variant the classifier produced - not the first alternative.
    std::vector<Type> nonNullish;
    for (const Type& part : ci.type.parts) {
        if (!part.isNullish()) nonNullish.push_back(part);
    }
    const bool found = !nonNullish.empty();
    Type inner =
        found ? Type::unionOf(std::move(nonNullish)) : Type::undefined();
    // The stripped union rebuilds its acknowledgement from the outer union:
    // `unionOf` only propagates the flag when splicing a Union-kind input,
    // and the parts here are the outer union's own non-nullish members, so
    // carry the outer node's ack onto the rebuild explicitly (without it a
    // general heterogeneous arm-(e) inner would classify unrepresentable).
    if (found) inner.perfAcked = ci.type.perfAcked;
    const CppInfo innerInfo = found ? classify(inner) : CppInfo{};
    std::string held;
    if (found && innerInfo.shape == Shape::Union) {
        // The variant overload lives in cp3::runtime::unions; the root
        // namespace has no variant typeOf.
        held = ci.shape == Shape::Maybe
                   ? "::cp3::runtime::unions::typeOf(cp3_v.value())"
                   : "::cp3::runtime::unions::typeOf(*cp3_v)";
    } else {
        const std::string answer = found ? typeofShape(innerInfo) : std::string();
        if (answer.empty()) {
            reportTypeError(u, "typeof of this value has no static answer");
            return "std::string(\"undefined\")";
        }
        held = "std::string(\"" + answer + "\")";
    }
    if (ci.shape == Shape::Maybe) {
        return "([&]{ const auto& cp3_v = (" + expr(*u.operand) +
               "); if (cp3_v.isNull()) return std::string(\"null\"); "
               "if (cp3_v.isUndefined()) return "
               "std::string(\"undefined\"); return " +
               held + "; }())";
    }
    const char* empty =
        (ci.emptyKind == NullishKind::Null) ? "null" : "undefined";
    return "([&]{ const auto& cp3_v = (" + expr(*u.operand) +
           "); return cp3_v.has_value() ? " + held + " : std::string(\"" + empty +
           "\"); }())";
}

std::string Generator::emitTypeof(const UnaryExpr& u) {
    const CppInfo ci = info(*u.operand);
    // A regex value is a reference (object) type: `typeof r === "object"`
    // (D16; the shape itself is Unknown, so the switch cannot decide it).
    if (ci.type.kind == TypeKind::Class && ci.type.name == "RegExp") {
        return "std::string(\"object\")";
    }
    // A concrete operand type answers by its own kind, ahead of the generic
    // shape: classify widens an integer literal (and a literal-only
    // arithmetic result) to Shape::Number, but its default type is the
    // exact native width (`typeof 5`, `typeof (1 + 1)`, `typeof -5` are
    // "i32"). Union/optional/enum operands keep their shape arms below -
    // their kinds never match here - and a plain `number`/`f64` operand
    // still answers "f64".
    const Type operandType = effectiveType(*u.operand);
    switch (operandType.kind) {
        case TypeKind::Native:
            if (nativeById(operandType.name) != nullptr) {
                return "std::string(\"" + operandType.name + "\")";
            }
            break;
        case TypeKind::F64: {
            if (const auto width = integerLiteralTypeof(
                    [this](const Expr& e) { return effectiveType(e); },
                    *u.operand)) {
                return "std::string(\"" + *width + "\")";
            }
            return "std::string(\"f64\")";
        }
        case TypeKind::String: return "std::string(\"string\")";
        case TypeKind::Boolean: return "std::string(\"bool\")";
        case TypeKind::Literal: {
            if (const std::string width =
                    integerLiteralTypeofName(operandType);
                !width.empty()) {
                return "std::string(\"" + width + "\")";
            }
            switch (operandType.literalBase) {
                case TypeKind::String: return "std::string(\"string\")";
                case TypeKind::Boolean: return "std::string(\"bool\")";
                case TypeKind::F64: return "std::string(\"f64\")";
                default: break;
            }
            break;
        }
        default: break;
    }
    switch (ci.shape) {
        case Shape::Number: return "std::string(\"f64\")";
        case Shape::Native: return "std::string(\"" + nativeTypeofName(ci) + "\")";
        case Shape::String: return "std::string(\"string\")";
        case Shape::Bool: return "std::string(\"bool\")";
        case Shape::Undefined: return "std::string(\"undefined\")";
        case Shape::Null: return "std::string(\"null\")";
        case Shape::Object: return "std::string(\"object\")";
        case Shape::Enum: {
            // By backing kind: a string-backed enum is "string"; a native
            // backing recorded on the type spells its own width; every
            // other (cp3 `number`-backed) enum is "f64". The enum's own
            // model says whether it is string-backed.
            const auto found = enums_.find(ci.type.name);
            const bool isString =
                found != enums_.end() && found->second.stringBacked;
            std::string answer = isString ? "string" : "f64";
            if (!isString) {
                for (const Type& part : ci.type.parts) {
                    if (part.kind == TypeKind::Native &&
                        nativeById(part.name) != nullptr) {
                        answer = part.name;
                        break;
                    }
                }
            }
            return "std::string(\"" + answer + "\")";
        }
        case Shape::Union:
            // A primitive union reports the held alternative.
            return "::cp3::runtime::unions::typeOf(" + expr(*u.operand) + ")";
        case Shape::Optional:
        case Shape::Maybe: return emitTypeofOption(u, ci);
        default: {
            const std::string answer = typeofShape(ci);
            if (!answer.empty()) return "std::string(\"" + answer + "\")";
            reportTypeError(u, "typeof of this value has no static answer");
            return "std::string(\"undefined\")";
        }
    }
}

}  // namespace cp3
