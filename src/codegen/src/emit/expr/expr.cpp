// =============================================================================
// src/codegen/src/emit/expr.cpp - codegen expression lowering (STYLE.md §8).
//
// The expression emitter: literals, identifiers, templates, the `tsCall`/
// `cond` value-vs-condition adapters, and the operator forms. Logical
// operators use JS truthiness (`cp3_truthy` lambdas); `??` uses a real
// nullish (not truthiness) test. A node with no C++ spelling reports a codegen
// diagnostic and emits a compilable stub (never throw, never abort). Calls
// (including `console.*`)
// live in emit_call.cpp; the async / promise / timer surface in emit_async.cpp.
// =============================================================================
#include "detail/generator/generator.h"
#include "cp3/core/shared_memory_types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/expr/expr_mixed.h"
#include "detail/expr/expr_ops.h"
#include "detail/generator/family.h"
#include "detail/generator/mangle.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

using namespace detail;

namespace {

// The C++ token for one exact integer magnitude: a plain `LL`/`ULL` literal up
// to 64 bits, and a `(high << 64) | low` expression above (no 128-bit literal
// suffix exists). Always parenthesized in the 128-bit form so a surrounding
// unary `-` binds to the whole value.
std::string nativeIntegerToken(unsigned __int128 magnitude,
                               const NativeTypeInfo& row) {
    constexpr unsigned long long kMax64 = ~0ULL;
    if (magnitude <= static_cast<unsigned __int128>(kMax64)) {
        const unsigned long long value =
            static_cast<unsigned long long>(magnitude);
        const std::string digits = std::to_string(value);
        if (!row.isSigned) return digits + "ULL";
        if (value <= (kMax64 >> 1)) return digits + "LL";
        return "static_cast<unsigned __int128>(" + digits + "ULL)";
    }
    const unsigned long long low =
        static_cast<unsigned long long>(magnitude);
    const unsigned long long high =
        static_cast<unsigned long long>(magnitude >> 64);
    return "((static_cast<unsigned __int128>(" + std::to_string(high) +
           "ULL) << 64) | " + std::to_string(low) + "ULL)";
}

// An integer literal written directly into a native-integer context. The
// literal's `number` value is a double, so the 64/128-bit boundaries must come
// from the source spelling; `nativeCanRepresentLiteral` applies the same fit
// rule sema used, and the explicit cast gives the C++ expression the target's
// type (a bare `ULL`/`LL` token has the literal's own promoted type).
//
// 128-bit targets have no literal suffix: the value is spelled as
// `(high << 64) | low` over two 64-bit halves, which every C++ compiler that
// has `__int128` accepts.
std::string nativeIntegerLiteralText(const std::string& raw,
                                     const Type& target) {
    if (!isNativeInteger(target)) return std::string();
    const NativeTypeInfo* row = nativeById(target.name);
    if (row == nullptr) return std::string();
    bool negative = false;
    unsigned __int128 magnitude = 0;
    if (!parseExactIntegerLiteral(raw, negative, magnitude)) {
        return std::string();
    }
    if (!nativeCanRepresentLiteral(target, Type::numberLiteral(0.0, raw))) {
        return std::string();
    }
    if (magnitude == 0) negative = false;
    const std::string cpp = row->cpp;
    // The most negative value of a signed type has no positive spelling:
    // write it as -(MAX) - 1 so the magnitude stays representable.
    const bool minValue =
        row->isSigned && negative &&
        magnitude ==
            (static_cast<unsigned __int128>(1)
             << static_cast<unsigned>(row->bits - 1));
    if (minValue) {
        const unsigned __int128 reduced = magnitude - 1;
        return "static_cast<" + cpp + ">(-" + nativeIntegerToken(reduced, *row) +
               " - 1)";
    }
    return "static_cast<" + cpp + ">(" + (negative ? "-" : "") +
           nativeIntegerToken(magnitude, *row) + ")";
}

// =============================================================================
// Arm-(e) general heterogeneous union literal targets.
//
// When `expected_` is a union node classify() spelled through arm (e) (see
// support/type/type_classify.cpp), a plain literal text would leave the
// variant alternative to overload resolution - ambiguous or outright wrong
// for the exact-width members. The literal arms below instead wrap the
// converted literal in `VariantCpp(std::in_place_type<Alt>, converted)`
// (inside `std::optional<VariantCpp>(...)` when the union carries one
// nullish flavor), with the alternative chosen by the pinned rule:
//   * string literal -> the `std::string` part, bool -> the `bool` part;
//   * fractional-spelling literal -> the `float` (f32) part if present,
//     else the `double` part;
//   * integer-spelling literal -> the native-integer parts that exactly
//     represent it (`nativeCanRepresentLiteral`): exactly one fit wins;
//     several fits are a sema error, and the codegen fallback is the first
//     fit in canonical (lexicographic) spelling order; when the only fits
//     are float parts, `double` (f64) is preferred over `float` (f32).
// Detection re-derives arm (e) from classify(): the node must be an acked
// union classify spells as a Union/Optional, and the flagless stripped
// union must NOT already classify as a value union - otherwise the
// tagged/value/nullish-scalar arms (a)/(b)/(d) own the type with their
// grandfathered spellings and plain literal text keeps flowing.
// =============================================================================

struct GeneralUnionTarget {
    bool active = false;
    std::string variantCpp;   // the inner variant spelling
    std::string optionalCpp;  // the full spelling when optionalWrap
    bool optionalWrap = false;
    std::vector<Type> parts;  // non-nullish parts, first per C++ spelling
};

std::string generalPartSpelling(const Type& part) {
    return classify(part).cpp;
}

GeneralUnionTarget generalUnionTarget(const Type& t) {
    GeneralUnionTarget out;
    if (t.kind != TypeKind::Union || !t.perfAcked) return out;
    bool hasNull = false, hasUndefined = false;
    std::vector<Type> nonNullish;
    for (const Type& part : t.parts) {
        if (part.isNull()) {
            hasNull = true;
        } else if (part.isUndefined() || part.isVoid()) {
            hasUndefined = true;
        } else {
            nonNullish.push_back(part);
        }
    }
    if (nonNullish.size() < 2 || (hasNull && hasUndefined)) return out;
    const CppInfo ci = classify(t);
    if (!ci.representable || (ci.shape != Shape::Union &&
                              ci.shape != Shape::Optional)) {
        return out;
    }
    // Grandfathered inner shapes (arms (a)/(b), or (d) over them) already
    // classify flagless; arm (e) is the only spelling that needs the ack.
    if (classify(Type::unionOf(nonNullish)).shape == Shape::Union) return out;
    Type inner = Type::unionOf(nonNullish);
    inner.perfAcked = t.perfAcked;
    const CppInfo innerInfo = classify(inner);
    if (!innerInfo.representable || innerInfo.shape != Shape::Union) {
        return out;
    }
    out.active = true;
    out.variantCpp = innerInfo.cpp;
    out.optionalWrap = ci.shape == Shape::Optional;
    out.optionalCpp = ci.cpp;
    for (const Type& part : nonNullish) {
        const std::string spelling = generalPartSpelling(part);
        const bool seen = std::any_of(
            out.parts.begin(), out.parts.end(), [&](const Type& kept) {
                return generalPartSpelling(kept) == spelling;
            });
        if (!seen) out.parts.push_back(part);
    }
    return out;
}

std::string wrapGeneralLiteral(const GeneralUnionTarget& gt,
                               const std::string& altCpp,
                               const std::string& converted) {
    std::string text = gt.variantCpp + "(std::in_place_type<" + altCpp +
                       ">, " + converted + ")";
    if (gt.optionalWrap) text = gt.optionalCpp + "(" + text + ")";
    return text;
}

bool isIntegerSpelling(const std::string& raw) {
    bool negative = false;
    unsigned __int128 magnitude = 0;
    return parseExactIntegerLiteral(raw, negative, magnitude);
}

// The wrapped text of a number literal (raw spelling + double value, sign
// already applied for a negated literal) into an arm-(e) union target, or
// "" when no alternative represents it.
std::string generalNumberLiteralText(const GeneralUnionTarget& gt,
                                     const std::string& raw, double value) {
    const Type* f64Part = nullptr;
    const Type* f32Part = nullptr;
    std::vector<const Type*> intParts;
    for (const Type& part : gt.parts) {
        const std::string spelling = generalPartSpelling(part);
        if (spelling == "double") {
            f64Part = &part;
        } else if (part.kind == TypeKind::Native && part.name == "f32") {
            f32Part = &part;
        } else if (isNativeInteger(part)) {
            intParts.push_back(&part);
        }
    }
    if (!isIntegerSpelling(raw)) {
        // Fractional spelling: f32 if present, else f64.
        if (f32Part != nullptr) {
            return wrapGeneralLiteral(
                gt, "float",
                "static_cast<float>(" + numberLiteralText(value) + ")");
        }
        if (f64Part != nullptr) {
            return wrapGeneralLiteral(gt, "double", numberLiteralText(value));
        }
        return std::string();
    }
    // Integer spelling: native-integer parts that exactly represent it, in
    // canonical (lexicographic) spelling order.
    std::sort(intParts.begin(), intParts.end(),
              [](const Type* a, const Type* b) {
                  return generalPartSpelling(*a) < generalPartSpelling(*b);
              });
    const Type literal = Type::numberLiteral(value, raw);
    for (const Type* part : intParts) {
        if (!nativeCanRepresentLiteral(*part, literal)) continue;
        const std::string exact = nativeIntegerLiteralText(raw, *part);
        if (!exact.empty()) {
            return wrapGeneralLiteral(gt, generalPartSpelling(*part), exact);
        }
    }
    // No integer part fits: f64 preferred over f32.
    if (f64Part != nullptr) {
        return wrapGeneralLiteral(gt, "double", numberLiteralText(value));
    }
    if (f32Part != nullptr) {
        return wrapGeneralLiteral(
            gt, "float", "static_cast<float>(" + numberLiteralText(value) + ")");
    }
    return std::string();
}

// True for a Record<string, V> / Map<string, V> receiver (the canonical
// Record type, docs/design/record-index-signatures.md). Only the exact
// non-nullish Map qualifies: a nullable/union receiver must be narrowed
// before subscripting (the member-call surface has the same rule).
bool isStringKeyMap(const Type& t) {
    if (t.kind != TypeKind::Class || t.name != "Map" || t.parts.size() < 2) {
        return false;
    }
    const Type& key = t.parts[0];
    return key.isString() ||
           (key.isLiteral() && key.literalBase == TypeKind::String) ||
           key.kind == TypeKind::TypeParam;
}

// True for either optional wrapper spelling: `std::optional<T>`, and the
// counted-handle `::cp3::runtime::OptionalHandle<T>` the classify arms spell
// for a nullable handle type (support/type/value_shapes.cpp,
// support/type/type_classify.cpp).
bool isOptionalSpelling(const std::string& cpp) {
    return cpp.rfind("std::optional<", 0) == 0 ||
           cpp.rfind("::cp3::runtime::OptionalHandle<", 0) == 0;
}

// The integer-domain spelling of a top-int64 register read: the read of a
// proven entry-body binding spells `static_cast<double>(cp3_i64v_N)`, which
// the native `%`/`/` shortcut (and the proven plain add/sub) in emitBinary
// cannot use - there is no `%` on a double, and a double `/` is not integer
// division. Returns `text` unchanged unless it is exactly that cast of a
// proven register, in which case the bare alias (the same value, in the
// integer domain) is the operand.
std::string integerDomainText(
    const std::string& text,
    const std::unordered_map<std::string, TopInt64Binding>& topInt64Bindings) {
    for (const auto& entry : topInt64Bindings) {
        if (text == "static_cast<double>(" + entry.second.alias + ")") {
            return entry.second.alias;
        }
    }
    return text;
}

}  // namespace

// A whole array in a formatter or truthiness test pulls the arr family block
// (D69), even when this unit never spells the C++ type itself.
void Generator::noteFamilyUse(const Expr& e) {
    const CppInfo ci = info(e);
    if (ci.shape == Shape::Array || ci.shape == Shape::TypedArray) {
        needsTypedArray_ = true;
    }
}

// The expression entry point: inside an int64 fast-path attempt a node whose
// type is `number` is lowered by the fast path (int_mode.cpp); everything else
// uses the ordinary emitter below, whose operands still route through here, so
// a `number` operand of a non-number expression (a truthiness test, a
// comparison, a template hole) is the int64 value.
std::string Generator::expr(const Expr& e) {
    // A call/construction/await/delete or a write outside a statement position
    // is an observable side effect the fast body must not run (the wrapper
    // re-runs the double body after a bail, so it would happen twice).
    if (intOn()) intGuardExpr(e);
    if (intOn() && numberTyped(e)) return intNumberExpr(e);
    std::string text = exprPlain(e);
    if (sema_.parallelCheckedWrites.count(e.nodeId)) {
        needsParallel_ = true;
        text = "::cp3::runtime::parallelWrite(" + text + ")";
    }
    // Spec 04 / TS parity: an enum value is a C++ `enum class` and does not
    // promote to `double` implicitly. When the context wants a `number`,
    // the conversion happens here at the boundary.
    if (expected_ && expected_->kind == TypeKind::F64 && !text.empty() &&
        info(e).shape == Shape::Enum) {
        text = "static_cast<double>(" + text + ")";
    }
    return text;
}

// A comparison operand. `x % y` is the one expression whose zero-sign bail is
// droppable here: `imod` exists to reproduce `-0.0`, and a comparison cannot
// tell `-0` from `+0`, so the exact integer remainder is observed identically.
std::string Generator::exprCmp(const Expr& e) {
    if (!intOn() || e.kind != NodeKind::BinaryExpr) return expr(e);
    const auto& b = static_cast<const BinaryExpr&>(e);
    if (b.op != BinaryOp::Modulo || !b.left || !b.right || !numberTyped(*b.left) ||
        !numberTyped(*b.right)) {
        return expr(e);
    }
    const std::string lhs = expr(*b.left);
    const std::string rhs = expr(*b.right);
    // A known non-zero divisor needs no check at all. Anything else keeps the
    // divisor test (`x % 0` must still reach the double body's NaN).
    if (auto k = integralLiteralValue(*b.right); k && *k != 0) {
        return "(" + lhs + " % " + std::to_string(*k) + ")";
    }
    return "::cp3::runtime::arith::imodCmp(" + lhs + ", " + rhs + ")";
}

std::string Generator::exprPlain(const Expr& e) {
    switch (e.kind) {
        case NodeKind::NumberLiteral: {
            const auto& literal = static_cast<const NumberLiteral&>(e);
            if (expected_ && expected_->isNative() && expected_->name == "f128") {
                bool negative = false;
                unsigned __int128 magnitude = 0;
                if (parseExactIntegerLiteral(literal.raw, negative, magnitude)) {
                    const auto token = nativeIntegerToken(magnitude, *nativeById("u128"));
                    return "static_cast<::cp3::runtime::F128>(" + token + ")";
                }
                std::string raw = literal.raw;
                raw.erase(std::remove(raw.begin(), raw.end(), '_'), raw.end());
                return "::cp3::runtime::parseF128(" + cppStringLiteral(raw) + ")";
            }
            if (expected_ && isNativeInteger(*expected_)) {
                const std::string exact =
                    nativeIntegerLiteralText(literal.raw, *expected_);
                if (!exact.empty()) return exact;
            }
            // An arm-(e) general union target pins the exact alternative.
            if (expected_) {
                if (const GeneralUnionTarget gt = generalUnionTarget(*expected_);
                    gt.active) {
                    if (std::string text = generalNumberLiteralText(
                            gt, literal.raw, literal.value);
                        !text.empty()) {
                        return text;
                    }
                }
            }
            return numberLiteralText(literal.value);
        }
        case NodeKind::StringLiteral: {
            // Emit as a typed std::string: a bare literal would bind to
            // `cp3_ts(bool)`/`cp3_truthy(bool)` and print every literal as "true".
            const std::string text =
                "std::string(" +
                cppStringLiteral(static_cast<const StringLiteral&>(e).value) + ")";
            if (expected_) {
                if (const GeneralUnionTarget gt = generalUnionTarget(*expected_);
                    gt.active) {
                    for (const Type& part : gt.parts) {
                        if (generalPartSpelling(part) == "std::string") {
                            return wrapGeneralLiteral(gt, "std::string", text);
                        }
                    }
                }
            }
            return text;
        }
        case NodeKind::BoolLiteral: {
            const bool value = static_cast<const BoolLiteral&>(e).value;
            if (expected_) {
                if (const GeneralUnionTarget gt = generalUnionTarget(*expected_);
                    gt.active) {
                    for (const Type& part : gt.parts) {
                        if (generalPartSpelling(part) == "bool") {
                            return wrapGeneralLiteral(gt, "bool",
                                                      value ? "true" : "false");
                        }
                    }
                }
            }
            return value ? "true" : "false";
        }
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral: {
            // A nullish literal for an optional slot must lower to
            // `std::nullopt`: a bare `nullptr` would construct an
            // `optional<Ref<T>>` *containing* a null pointer (has_value()
            // true), so `return null` from a `T | null` function would
            // never compare equal to null. Mirrors the constructor-argument
            // rule in emit/class/class_expr.cpp; `expected_` carries the
            // slot's type (return / initializer / argument).
            // `Maybe<T>` (`T | null | undefined`) is NOT an optional: each
            // flavor has its own constructor, so the literals keep their
            // flavored spellings there.
            if (expected_) {
                const CppInfo ec = classify(*expected_);
                if (ec.shape == Shape::Optional) {
                    return "std::nullopt";
                }
            }
            return e.kind == NodeKind::NullLiteral
                       ? "nullptr"
                       : "cp3::runtime::undefined";
        }
        case NodeKind::RegExpLiteral: return emitRegexLiteral(static_cast<const RegExpLiteral&>(e));
        case NodeKind::Identifier:
            return emitIdentifier(static_cast<const Identifier&>(e));
        case NodeKind::ThisExpr:
            ++thisUses_;
            return "this";
        case NodeKind::TemplateLiteral:
            return emitTemplate(static_cast<const TemplateLiteral&>(e));
        case NodeKind::BinaryExpr:
            return emitBinary(static_cast<const BinaryExpr&>(e));
        case NodeKind::LogicalExpr:
            return emitLogical(static_cast<const LogicalExpr&>(e));
        case NodeKind::UnaryExpr:
            return emitUnary(static_cast<const UnaryExpr&>(e));
        case NodeKind::UpdateExpr:
            return emitUpdate(static_cast<const UpdateExpr&>(e));
        case NodeKind::ConditionalExpr:
            return emitConditional(static_cast<const ConditionalExpr&>(e));
        case NodeKind::AssignmentExpr:
            return emitAssignment(static_cast<const AssignmentExpr&>(e));
        case NodeKind::CallExpr:
            return emitCallOrFamily(static_cast<const CallExpr&>(e));
        case NodeKind::NewExpr:
            return emitNewExprValue(static_cast<const NewExpr&>(e));
        case NodeKind::ArrayLiteral:
            return arrayLiteralText(static_cast<const ArrayLiteral&>(e), Type::unknown());
        case NodeKind::IndexExpr: {
            const auto& ix = static_cast<const IndexExpr&>(e);
            // Record<string, V> / Map<string, V> read: reuse the exact C++
            // the `get` member call lowers to (`(recv)->get(key)`), so a
            // missing key yields `undefined` (std::nullopt) with the same
            // semantics as `r.get(k)`. The family dispatch owns the rest.
            if (ix.object && ix.index) {
                Type recv = effectiveType(*ix.object);
                if (recv.isLiteral()) recv = recv.literalBaseType();
                if (isStringKeyMap(recv)) {
                    needsCollections_ = true;
                    const std::string receiver = expr(*ix.object);
                    // The key is an index operand (see indexOperandText):
                    // the outer expectation describes the read value, not
                    // the key, so clear it while emitting the key.
                    const std::optional<Type> savedExpected = expected_;
                    expected_.reset();
                    const std::string key = expr(*ix.index);
                    expected_ = savedExpected;
                    return "(" + receiver + ")->get(" + key + ")";
                }
            }
            return emitIndexExpr(ix);
        }
        case NodeKind::AwaitExpr:
            return emitAwait(static_cast<const AwaitExpr&>(e));
        case NodeKind::MemberExpr:
            return emitMemberRead(static_cast<const MemberExpr&>(e));
        case NodeKind::ObjectLiteral: {
            // A class/interface/structural-object model literal first; else
            // the all-primitive value-struct path (emit/objects.cpp).
            const auto& lit = static_cast<const ObjectLiteral&>(e);
            if (std::string model = emitModelObjectLiteral(lit); !model.empty()) {
                return model;
            }
            return emitObjectLiteral(e);
        }
        case NodeKind::ArrowFunction:
            return emitArrowValue(e, static_cast<const ArrowFunction&>(e));
        case NodeKind::WeakExpr:
        case NodeKind::RangeExpr:
        case NodeKind::SpreadElement:
        case NodeKind::AsExpr:
        case NodeKind::NonNullExpr:
        default:
            // The expression forms the ordinary table does not own: the weak
            // link wrapper, a range used as a value, a spread outside its
            // legal position.
            return emitExtendedExpr(e);
    }
}

// The expression forms the ordinary table does not own.
std::string Generator::emitExtendedExpr(const Expr& e) {
    switch (e.kind) {
        case NodeKind::WeakExpr:
            return emitWeakValue(static_cast<const WeakExpr&>(e));
        case NodeKind::RangeExpr:
            return emitRangeValue(static_cast<const RangeExpr&>(e));
        case NodeKind::AsExpr: {
            // `expr as Type` - between related class types the handle is
            // reinterpreted (static_pointer_cast); for numeric conversions
            // the value is converted.
            const auto& asExpr = static_cast<const AsExpr&>(e);
            if (!asExpr.expression) return "0.0";
            const Type targetType = effectiveType(e);
            // `[] as string[]`: the assertion's element type flows into the
            // empty literal - the `arrayLiteralText` lowering needs it and
            // the cast is the only place it can come from.
            std::optional<std::string> castArray;
            if (asExpr.expression->kind == NodeKind::ArrayLiteral) {
                const auto& inner =
                    static_cast<const ArrayLiteral&>(*asExpr.expression);
                const Type elem = arrayElemOf(targetType);
                if (inner.elements.empty() && !elem.isUnknown()) {
                    castArray = arrayLiteralText(inner, elem);
                }
            }
            const std::string value =
                castArray ? *castArray : expr(*asExpr.expression);
            const CppInfo targetInfo = classify(targetType);
            const CppInfo sourceInfo = info(*asExpr.expression);
            if (targetInfo.shape == Shape::ClassRef) {
                const std::string element = targetInfo.cpp.substr(
                    targetInfo.cpp.find('<') + 1, targetInfo.cpp.rfind('>') -
                    targetInfo.cpp.find('<') - 1);
                // `x as Node` from a `Node | null` source: the source value
                // is the whole optional wrapper (`std::optional<H>` or
                // `OptionalHandle<H>`), never a plain handle, so a direct
                // static_pointer_cast on it cannot compile. `as` is a JS
                // assertion (a null source stays null), so unwrap the
                // engaged handle and yield a null plain handle when empty.
                bool sourceOptional =
                    sourceInfo.shape == Shape::Optional ||
                    sourceInfo.shape == Shape::Maybe ||
                    isOptionalSpelling(sourceInfo.cpp);
                bool sourceMaybe = sourceInfo.shape == Shape::Maybe;
                std::string sourceHandleCpp = sourceInfo.cpp;
                if (isOptionalSpelling(sourceInfo.cpp) ||
                    sourceInfo.cpp.rfind("cp3::runtime::Maybe<", 0) == 0) {
                    const std::size_t b = sourceInfo.cpp.find('<');
                    const std::size_t e = sourceInfo.cpp.rfind('>');
                    if (b != std::string::npos && e > b) {
                        sourceHandleCpp =
                            sourceInfo.cpp.substr(b + 1, e - b - 1);
                    }
                }
                if (!sourceOptional &&
                    asExpr.expression->kind == NodeKind::Identifier) {
                    // A narrowed identifier's sema type is the inner handle
                    // while its storage is still the optional wrapper (the
                    // NonNullExpr identifier fallback below). Class handles
                    // are never unwrapped by emitIdentifier, so the emitted
                    // value here is still wrapper-shaped.
                    const auto& idNode =
                        static_cast<const Identifier&>(*asExpr.expression);
                    if (const auto binding = lookup(idNode.name)) {
                        const CppInfo bi = classify(binding->type);
                        if (bi.shape == Shape::Optional ||
                            bi.shape == Shape::Maybe ||
                            isOptionalSpelling(bi.cpp)) {
                            sourceOptional = true;
                            sourceMaybe = bi.shape == Shape::Maybe;
                            sourceHandleCpp = bi.cpp;
                            const std::size_t b = bi.cpp.find('<');
                            const std::size_t e = bi.cpp.rfind('>');
                            if ((isOptionalSpelling(bi.cpp) ||
                                 bi.cpp.rfind("cp3::runtime::Maybe<", 0) == 0) &&
                                b != std::string::npos && e > b) {
                                sourceHandleCpp =
                                    bi.cpp.substr(b + 1, e - b - 1);
                            }
                        }
                    }
                }
                if (!sourceOptional &&
                    (value.rfind("([&]() -> std::optional<", 0) == 0 ||
                     value.rfind("([&]() -> ::cp3::runtime::OptionalHandle<", 0) == 0 ||
                     value.rfind("([&]() -> cp3::runtime::OptionalHandle<", 0) == 0)) {
                    // An optional-chained (`?.`) source mints an
                    // optional-returning lambda (emitMemberRead): the value
                    // text itself is wrapper-shaped.
                    sourceOptional = true;
                }
                // One plain-handle cast. A CycleRef is a counted control
                // pointer, not a shared_ptr, so static_pointer_cast cannot
                // name it even for a plain source; rebuild the target handle
                // from the shared control block instead. A LocalRef identity
                // cast needs no cast at all (LocalRef classes admit no
                // inheritance, so no related-type cast exists for them).
                const auto castHandle = [&](const std::string& handle) {
                    if (targetInfo.cpp.rfind("::cp3::runtime::CycleRef<", 0) == 0) {
                        return targetInfo.cpp + "(" + handle + ".control())";
                    }
                    if (targetInfo.cpp.rfind("::cp3::runtime::LocalRef<", 0) == 0 &&
                        sourceHandleCpp == targetInfo.cpp) {
                        return "(" + handle + ")";
                    }
                    return "std::static_pointer_cast<" + element + ">(" +
                           handle + ")";
                };
                if (sourceOptional) {
                    const std::string has =
                        sourceMaybe ? "hasValue()" : "has_value()";
                    const std::string held =
                        sourceMaybe ? "cp3_v.value()" : "(*cp3_v)";
                    return "([&]{ auto cp3_v = (" + value +
                           "); return cp3_v." + has + " ? " +
                           castHandle(held) + " : " + targetInfo.cpp +
                           "{}; }())";
                }
                return castHandle(value);
            }
            // A native target is an explicit, checked narrowing (widening
            // passes through the same helper). A native source targeting
            // `number` is the one explicit precision-losing direction.
            if (targetType == Type::native("f128")) {
                if (asExpr.expression->kind == NodeKind::NumberLiteral) {
                    const auto saved = expected_;
                    expected_ = targetType;
                    const auto literal = expr(*asExpr.expression);
                    expected_ = saved;
                    return literal;
                }
                return "::cp3::runtime::widenF128(" + value + ")";
            }
            if (sourceInfo.type == Type::native("f128") &&
                (targetInfo.shape == Shape::Native || targetInfo.shape == Shape::Number)) {
                return "::cp3::runtime::narrowF128<" + targetInfo.cpp + ">(" + value + ")";
            }
            if (targetInfo.shape == Shape::Native) {
                return "::cp3::runtime::checked::narrow<" + targetInfo.cpp +
                       ">(static_cast<double>(" + value + "), \"" +
                       targetType.name + "\")";
            }
            if (targetInfo.shape == Shape::Number &&
                sourceInfo.shape == Shape::Native) {
                return "static_cast<double>(" + value + ")";
            }
            return "(" + value + ")";
        }
        case NodeKind::NonNullExpr: {
            // `expr!` - a null check that throws an Error on null.
            const auto& nonNull = static_cast<const NonNullExpr&>(e);
            if (!nonNull.expression) return "0.0";
            const std::string value = expr(*nonNull.expression);
            const CppInfo ci = nonNull.expression ? info(*nonNull.expression) : CppInfo{};
            bool isOptional =
                ci.shape == Shape::Optional || ci.shape == Shape::Maybe ||
                isOptionalSpelling(ci.cpp);
            // The narrowed expression type may already be the non-null
            // inner type (a guard narrowed it), while the variable's storage
            // is still `std::optional<...>`: decide from the declared
            // binding type in that case, or the unwrap is skipped and the
            // member access lands on the optional itself.
            if (!isOptional && nonNull.expression &&
                nonNull.expression->kind == NodeKind::Identifier) {
                const auto& idNode =
                    static_cast<const Identifier&>(*nonNull.expression);
                if (const auto binding = lookup(idNode.name)) {
                    const CppInfo bi = classify(binding->type);
                    isOptional = bi.shape == Shape::Optional ||
                                 bi.shape == Shape::Maybe ||
                                 isOptionalSpelling(bi.cpp);
                }
            }
            if (!isOptional &&
                (value.rfind("([&]() -> std::optional<", 0) == 0 ||
                 value.rfind("([&]() -> ::cp3::runtime::OptionalHandle<", 0) == 0 ||
                 value.rfind("([&]() -> cp3::runtime::OptionalHandle<", 0) == 0)) {
                // An optional-chained operand (`x?.y!`): emitMemberRead
                // mints an optional-returning lambda while sema types the
                // operand as the inner value, so the emitted text itself is
                // the only wrapper-shaped evidence.
                isOptional = true;
            }
            const std::string unwrap =
                isOptional ? "cp3_v.value()" : "cp3_v";
            return "[&]{ auto cp3_v = " + value +
                   "; if (!cp3_v) throw ::cp3::runtime::Thrown::makeError("
                   "::cp3::runtime::makeRef<::cp3::Error>(\"non-null assertion failed\")); "
                   "return " + unwrap + "; }()";
        }
        case NodeKind::SpreadElement:
            // A spread is only meaningful in an argument list or an array /
            // object literal; every one of those forms handles it before the
            // expression emitter sees it, so reaching this point is a program
            // error.
            reportTypeError(e, "a spread element is only valid in an argument "
                               "list or an array/object literal");
            return "0.0";
        default:
            reportTypeError(e, "unsupported expression");
            return "0.0";
    }
}

// `{ weak: value }` is the weak-link wrapper (spec §11): the value is stored
// as a weak reference, so the link does not add to the target's strong count.
// The link's target type comes from the value (a class instance), so the C++
// spelling is a `WeakRef<T>` built from the strong handle.
std::string Generator::emitWeakValue(const WeakExpr& w) {
    if (!w.value) {
        reportTypeError(w, "a weak link needs a target value");
        return "0.0";
    }
    needsRef_ = true;
    if (isNullishLiteral(*w.value)) {
        // An empty link: the target type can only come from the context (a
        // `T | null` binding or field).
        detail::WeakPointee pointee;
        if (expected_) pointee = weakPointee(stripNullish(*expected_));
        if (pointee.empty()) {
            reportTypeError(w, "a weak link needs a target type");
            return "0.0";
        }
        return weakRefCpp(pointee) + "(std::nullptr_t{})";
    }
    const Type value = effectiveType(*w.value);
    if (classify(value).shape != Shape::ClassRef) {
        reportTypeError(w, "a weak link needs a class instance");
        return "0.0";
    }
    // The class template argument is deduced from the strong handle.
    return "::cp3::runtime::WeakRef(" + expr(*w.value) + ")";
}

// A range used as a value (`const r = 0..5;`): sema types a range as a
// `number[]`, so the value is the range's elements - end-exclusive, the rule
// the `parallel.*` ranges use (D35).
std::string Generator::emitRangeValue(const RangeExpr& r) {
    if (!r.start || !r.end) {
        reportTypeError(r, "a range needs a start and an end");
        return "0.0";
    }
    needsTypedArray_ = true;
    const std::string values = freshLabel("range_");
    return "[&]{ std::vector<double> " + values +
           "; for (std::int64_t cp3_i = static_cast<std::int64_t>(" +
           expr(*r.start) + "); cp3_i < static_cast<std::int64_t>(" +
           expr(*r.end) + "); ++cp3_i) " + values +
           ".push_back(static_cast<double>(cp3_i)); return "
           "::cp3::runtime::makeArray<double>(std::move(" + values + ")); }()";
}

// A construction: a user class / interface / object model first (spec 15),
// then `new Worker(...)` (D80): a channel handle, not a class/family value.
// Then std/network + std/collections constructors, the builtin
// `new EventEmitter()` (D74), and the JS-compat family constructors;
// anything else reports.
std::string Generator::emitNewExprValue(const NewExpr& n) {
    if (std::string shared = emitSharedMemoryNew(n); !shared.empty()) return shared;
    if (std::string message = emitMessagingNew(n); !message.empty()) return message;
    if (std::string model = emitModelNew(n); !model.empty()) {
        return model;
    }
    if (std::string worker = emitWorkerNew(n); !worker.empty()) {
        return worker;
    }
    if (std::string net = emitNetworkNew(n); !net.empty()) {
        return net;
    }
    if (std::string coll = emitCollectionsNew(n); !coll.empty()) return coll;
    if (std::string text = emitTextNew(n); !text.empty()) return text;
    if (std::string url = emitUrlNew(n); !url.empty()) return url;
    if (std::string date = emitDateNew(n); !date.empty()) return date;

    if (std::string em = emitEventEmitterNew(n); !em.empty()) return em;
    if (std::string promise = emitPromiseNew(n); !promise.empty()) return promise;
    if (std::string data = emitByteBufferNew(n); !data.empty()) return data;
    return emitFamilyNew(n);
}

std::string Generator::emitMemberRead(const MemberExpr& m) {
    if (m.object && (m.property == "results" || m.property == "errors" ||
                     m.property == "failedIndices")) {
        const auto* receiver = sema_.typeOf(m.object->nodeId);
        if (receiver && receiver->name == "Error" && receiver->parts.size() == 1 &&
            isTupleType(receiver->parts.front())) {
            needsParallel_ = true;
            const std::string error = "::cp3::runtime::asParallelError(" + expr(*m.object) + ")";
            if (m.property != "results") return error + "->" + m.property;
            std::string args;
            for (const auto& t : receiver->parts.front().parts) {
                if (!args.empty()) args += ", ";
                args += classify(t).cpp;
            }
            return "::cp3::runtime::partialResults<" + args + ">(" + error + ")";
        }
    }
    if (m.property == "length" && m.object) {
        const Type tuple = effectiveType(*m.object);
        if (isTupleType(tuple)) {
            return "(static_cast<void>(" + expr(*m.object) + "), " +
                   std::to_string(tuple.parts.size()) + ".0)";
        }
    }
    if (std::string worker = workerMemberText(m); !worker.empty()) return worker;
    if (auto pool = poolMemberText(m); !pool.empty()) return pool;
    // A native binding's own member (`dm.Color`, `dm.Color.Red`): the
    // binding's recorded C++ names are the source of truth.
    if (std::string native = emitNativeMember(m); !native.empty()) {
        return native;
    }
    // An imported enum is linked as a type-only export (no C++ binding), but
    // its member surface still lowers: `Color.Green` is `Color::Green` in the
    // importing unit's namespace. Try the enum member before the link-miss
    // report so a known enum is not shadowed by `this type-only export`.
    if (std::string enumMember = emitEnumMember(m); !enumMember.empty()) {
        return enumMember;
    }
    // A property read through a namespace import/re-export: the link miss is
    // the use site's diagnostic (the same CP3304 the call path reports).
    if (std::string miss = linkedMemberMiss(m); !miss.empty()) {
        reportCodegenError(*m.object, diagcode::kUnresolvedImport,
                           "unresolved import: " + miss);
        return "0.0";
    }
    // Optional chain `a?.b.c`: when the receiver is optional, the whole
    // chain short-circuits to `undefined` instead of dereferencing null.
    if (m.optional && m.object) {
        const CppInfo recv = info(*m.object);
        const Type* st = sema_.typeOf(m.object->nodeId);
        const bool nullishSema =
            st && (st->isNullable() || st->isUnion() || st->isNullish());
        if (recv.shape == Shape::Optional || recv.shape == Shape::Maybe ||
            nullishSema) {
            Type recvType = effectiveType(*m.object);
            if (st && (st->isUnion() || st->isNullable()))
                recvType = stripNullish(*st);
            // Slice A declaration-init narrowing replaces the view with one
            // member of the declared storage (`null` for a null init, the
            // object shape for a value init) while the variable still holds
            // the optional wrapper. Handle-ness must therefore be read off
            // the storage's single non-nullish member, not the narrowed
            // view: `stripNullish(null)` is unknown, which misread a
            // `Ref`-held object/class as a value shape and emitted `.field`
            // on the handle. Single-member only: a multi-member (arm-e)
            // stripped storage is a variant union and keeps the existing
            // view-based decision (its reads unwrap via `std::get` in
            // emitIdentifier, untouched here).
            if (m.object->kind == NodeKind::Identifier) {
                const auto& idNode =
                    static_cast<const Identifier&>(*m.object);
                if (const auto binding = lookup(idNode.name)) {
                    const CppInfo storageInfo = classify(binding->type);
                    const bool storageWrapper =
                        storageInfo.shape == Shape::Optional ||
                        storageInfo.shape == Shape::Maybe ||
                        isOptionalSpelling(storageInfo.cpp);
                    if (storageWrapper) {
                        const Type storedMember =
                            stripNullish(binding->type);
                        if (!storedMember.isUnknown() &&
                            !storedMember.isNullish() &&
                            !storedMember.isUnion() &&
                            !storedMember.isNullable()) {
                            recvType = storedMember;
                        }
                    }
                }
            }
            // A class handle and a plain object shape are both held behind a
            // `Ref<T>`, so the field read uses `->` for either. Only the
            // remaining value shapes (a string, a primitive union) read
            // through the optional's value itself.
            const ClassModel* recvModel =
                classModelOf(stripNullish(recvType));
            const bool sharedMemory = isSharedMemoryType(stripNullish(recvType));
            bool isHandle = recvModel != nullptr || sharedMemory;
            std::vector<ObjectField> recvFields;
            if (!isHandle) {
                std::string structName;
                isHandle = objectShapeOf(stripNullish(recvType), structName,
                                         recvFields);
            }
            const Type* mt = sema_.typeOf(m.nodeId);
            CppInfo mi = mt ? classify(stripNullish(*mt)) : CppInfo{};
            if (!mi.representable) {
                // A null-init narrowed view types this read ambient, so
                // `mt` carries no member spelling. Recover it from the
                // resolved storage shape above instead of falling back to
                // `optional<double>` for every field type.
                for (const ObjectField& field : recvFields) {
                    if (field.name == m.property) {
                        mi = classify(stripNullish(field.type));
                        break;
                    }
                }
                if (!mi.representable && recvModel != nullptr &&
                    findClassAccessor(*recvModel, m.property, true) ==
                        nullptr) {
                    if (const ClassMemberModel* mem =
                            findClassMemberChain(*recvModel, m.property,
                                                 nullptr);
                        mem != nullptr && !mem->isMethod && !mem->isStatic) {
                        mi = classify(stripNullish(mem->type));
                    }
                }
            }
            const std::string optType =
                (mi.shape == Shape::Optional || mi.shape == Shape::Maybe)
                    ? mi.cpp
                    : (mi.representable ? "std::optional<" + mi.cpp + ">"
                                        : "std::optional<double>");
            return "([&]() -> " + optType + " { auto cp3_o = " +
                   expr(*m.object) +
                   "; if (!cp3_o.has_value()) return std::nullopt; "
                   "return cp3_o.value()" +
                   (isHandle ? "->" : ".") + mapIdent(m.property) +
                   (sharedMemory ? "()" : "") + "; })()";
        }
    }
    // A class / interface / object model member read first (spec 15); then the
    // builtin property reads (`Math.PI`, `path.sep`, `process.argv`,
    // `s.length`) and a std/json record field, then a member read of an object
    // value shape (`o.a`, `o?.a`); a receiver that may be null is a program
    // error, and every other unowned read is a type error at the use site.
    std::string value = emitModelMember(m);
    if (value.empty()) value = emitBuiltinMember(m);
    if (value.empty()) value = emitObject(m);
    if (!value.empty()) return value;
    // A type-parameter receiver (`p.x` where `p: T extends Point2`, spec §16)
    // reads the member off the C++ template parameter. `cp3_member_base`
    // dereferences a Ref<T> class handle and leaves a value struct alone.
    if (m.object && info(*m.object).shape == Shape::TypeParam) {
        return "cp3_member_base(" + expr(*m.object) + ")." +
               mapIdent(m.property);
    }
    // A receiver that may be null needs `?.`: reading it unguarded is a
    // program error in a statically typed language. A receiver whose value
    // shape has no spelling is a type error at the use site. A literal null
    // receiver (an assignment like `n.next = null` narrows the slot to
    // `null`) is the most precise instance of this class of error; report
    // the same "may be null" text the error reporter already uses, so
    // diagnostics keep that phrase for these cases too.
    const CppInfo recv = m.object ? info(*m.object) : CppInfo{};
    if (recv.shape == Shape::Optional || recv.shape == Shape::Maybe ||
        recv.shape == Shape::Null) {
        reportTypeError(m, "the receiver of '" + m.property +
                             "' may be null; use '?.' to read it safely");
        return "0.0";
    }
    reportTypeError(m, "property access '" + m.property +
                           "' has no C++ representation");
    return "0.0";
}

// A function value: the context's expected function type first (a binding
// annotation, a call argument, a field), else the arrow's own resolved type. A
// Listener-shaped one is boxed; a plain value-returning one becomes a
// `std::function`.
std::string Generator::emitArrowValue(const Expr& e, const ArrowFunction& a) {
    std::optional<Type> fnType;
    if (expected_ && expected_->kind == TypeKind::Function) {
        fnType = *expected_;
    } else {
        const Type own = effectiveType(a);
        if (own.kind == TypeKind::Function) fnType = own;
    }
    if (fnType && classify(*fnType).shape == Shape::Listener) {
        return emitListenerValue(e);
    }
    if (fnType) return emitArrow(a, {}, /*byValue=*/true);
    reportTypeError(e, "this function value has no callable type");
    return "0.0";
}

std::string Generator::emitIdentifier(const Identifier& id) {
    if (id.name == "undefined") return "cp3::runtime::undefined";
    if (id.name == "null") return "nullptr";
    // D22: the `super` value is the current instance viewed as its base.
    if (id.name == "super") {
        ++thisUses_;
        return "*this";
    }
    if (id.name == "NaN") return "std::numeric_limits<double>::quiet_NaN()";
    if (id.name == "Infinity") return "std::numeric_limits<double>::infinity()";
    if (id.name == "true") return "true";
    if (id.name == "false") return "false";
    // A `var` read that precedes its declaration (the binding is hoisted and
    // sema typed the read `undefined`): the C++ declaration does not exist yet,
    // so emit the value the binding holds at that point in JS.
    const auto binding = lookup(id.name);
    if (!binding) {
        // An imported binding of a whole-program build: the target unit's
        // qualified C++ name, or the link miss reported at the use site.
        if (const auto linked = linkedNames_.find(id.name);
            linked != linkedNames_.end()) {
            if (linked->second.cpp.empty()) {
                // The imported name has no C++ lowering (a namespace import, a
                // type-only export): the use site is a program error, the same
                // CP3304 the call path reports.
                reportCodegenError(id, diagcode::kUnresolvedImport,
                                   "unresolved import: " + linked->second.miss);
                return "0.0";
            }
            return linked->second.cpp;
        }
        if (const Type* t = sema_.typeOf(id.nodeId); t && t->isUndefined()) {
            return "cp3::runtime::undefined";
        }
        // A class name is a type, not a value: using one as a value (other
        // than as the receiver of a static member) has no C++ spelling.
        if (ModelRegistry::get().classByName(id.name) != nullptr) {
            reportTypeError(id, "a class is a type, not a value");
            return "0.0";
        }
        // A module-scope function used as a value (a named function passed as
        // an argument) is namespace-owned like any other global.
        return functions_.count(id.name) != 0 ? moduleRef(id.name)
                                              : mapIdent(id.name);
    }
    // The binding lives in an int64 register; |value| <= 2^53 under the proof,
    // so the conversion to cp3's double `number` is exact.
    if (const std::string text = int64ReadText(id.name); !text.empty()) {
        return text;
    }
    const std::string text =
        binding->global ? moduleRef(id.name) : mapIdent(id.name);
    if (binding->cell) {
        return text + ".get()";
    }
    // Storage is `std::optional<std::variant<...>>` (a mixed scalar to union
    // that carries a nullish member): sema's narrowed view either keeps a
    // variant alternative set (`number | string` -> the held variant) or one
    // single alternative (`string` -> std::get over the held value).
    if (binding->type.kind == TypeKind::Union) {
        std::vector<Type> nonNullish;
        for (const Type& part : binding->type.parts) {
            if (!part.isNullish()) nonNullish.push_back(part);
        }
        const CppInfo di = classify(binding->type);
        if (nonNullish.size() >= 2 &&
            (di.shape == Shape::Optional || di.shape == Shape::Maybe)) {
            // The stripped rebuild carries the outer union's acknowledgement
            // (a fresh `unionOf` of the parts is unacked), so an arm-(e)
            // inner variant classifies as a union here too.
            Type innerType = Type::unionOf(nonNullish);
            innerType.perfAcked = binding->type.perfAcked;
            const CppInfo diInner = classify(innerType);
            if (diInner.shape == Shape::Union) {
                const Type* narrowed = sema_.typeOf(id.nodeId);
                const CppInfo ni =
                    narrowed ? classify(*narrowed) : CppInfo{};
                if (ni.shape == Shape::Union) {
                    return "(*(" + text + "))";
                }
                // An arm-(e) inner may also narrow to a class/handle, object
                // or enum alternative; its spelling is the variant member
                // spelling (unique by the classify dedup), so the same
                // `std::get` unwrap applies. Grandfathered inner shapes
                // keep the primitive-only gate.
                const bool general =
                    generalUnionTarget(binding->type).active;
                if (isPrimitiveShape(ni.shape) ||
                    (general && (ni.shape == Shape::ClassRef ||
                                 ni.shape == Shape::Object ||
                                 ni.shape == Shape::Enum))) {
                    return "std::get<" + ni.cpp + ">(*(" + text + "))";
                }
            }
        }
    }
    // The branch narrowed this binding to a non-nullish view (`if (v ===
    // undefined) ... else`); the declared storage may be `optional<T>` /
    // `Maybe<T>` - read through the held value. Only primitives unwrap this
    // way: object/Ref receivers are handled by the model-member paths.
    if (const Type* t = sema_.typeOf(id.nodeId);
        t && !t->isUnknown() && !t->isError() && !t->isNullish() &&
        !t->isNullable() && !t->isUnion()) {
        const CppInfo di = classify(binding->type);
        const CppInfo ni = classify(*t);
        const bool primitive =
            isPrimitiveShape(ni.shape) || ni.shape == Shape::Enum;
        if (primitive && di.shape == Shape::Optional) {
            return "(*(" + text + "))";
        }
        if (primitive && di.shape == Shape::Maybe) {
            return "((" + text + ").value())";
        }
        // A mixed-family scalar union stored as std::variant<double,
        // std::string[, bool]>: sema narrowed the use site to a single member,
        // so spell that alternative with std::get<> (alternatives are unique).
        // An arm-(e) variant narrows to class/handle, object and enum
        // alternatives the same way (unique member spellings by dedup).
        const bool generalAlternative =
            generalUnionTarget(binding->type).active &&
            (ni.shape == Shape::ClassRef || ni.shape == Shape::Object ||
             ni.shape == Shape::Enum);
        if ((primitive || generalAlternative) && di.shape == Shape::Union) {
            return "std::get<" + ni.cpp + ">(" + text + ")";
        }
    }
    return text;
}

// console.log/format: route an argument into the runtime formatter. The
// argument's own emitter reports any genuinely unsupported node; this just
// selects the formatter, letting `cp3_ts` overload-resolution pick the type.
std::string Generator::tsCall(const Expr& e) {
    const CppInfo ci = info(e);
    // A class instance or interface wrapper formats only when it exposes a
    // `toString` (the generated overload); a structural object never does, and
    // an array of those has no formatter either. Reporting the use site keeps
    // the generated C++ compilable instead of failing overload resolution.
    if (!valueFormattable(ci.type)) {
        reportTypeError(e, "this value cannot be formatted");
        return "std::string(\"undefined\")";
    }
    noteFamilyUse(e);
    // An enum value formats by its backing kind (spec 04): the underlying
    // number for a number-backed enum, the member's string for a string-backed
    // one (the per-enum toString helper). An enum whose declaration did not
    // surface in this unit is an internal collection error, not a silent
    // formatter call.
    if (ci.shape == Shape::Enum) {
        const auto found = enums_.find(ci.type.name);
        if (found == enums_.end()) {
            reportCodegenError(
                e, diagcode::kInternalError,
                "internal error: enum '" + ci.type.name +
                    "' was not collected for formatting");
            return "0.0";
        }
        const std::string value = expr(e);
        if (found->second.stringBacked) {
            return "cp3_ts(cp3_enum_" + found->second.cpp + "_toString(" + value +
                   "))";
        }
        return "cp3_ts(static_cast<double>(" + value + "))";
    }
    // A `T | null` optional prints "null" when empty, whereas a
    // `T | undefined` / `T?` optional prints "undefined".
    CppInfo flavor = ci;
    if (e.kind == NodeKind::Identifier &&
        (ci.type.isNull() || ci.type.isUndefined())) {
        // A declaration initializer (or a condition) narrowed this read to
        // a nullish member view (`let v: f64 | null = null` reads as `null`)
        // while the variable still holds the declared optional storage, so
        // `ci` above lost the storage flavor. Recover it from the binding:
        // the empty slot renders the storage's flavor name (the `Maybe`
        // spelling keeps the plain path - its own `cp3_ts` prints the
        // stored flavor; a plain `null` binding's storage is Shape::Null
        // and never reaches this branch either).
        const auto& id = static_cast<const Identifier&>(e);
        if (const auto binding = lookup(id.name)) {
            const CppInfo storage = classify(binding->type);
            if (storage.shape == Shape::Optional ||
                storage.shape == Shape::Maybe) {
                flavor = storage;
            }
        }
    }
    if (flavor.shape == Shape::Optional &&
        flavor.emptyKind == NullishKind::Null) {
        return "cp3_ts_null(" + expr(e) + ")";
    }
    return "cp3_ts(" + expr(e) + ")";
}

std::string Generator::cond(const Expr& e) {
    noteFamilyUse(e);
    if (e.kind == NodeKind::LogicalExpr) {
        const auto& l = static_cast<const LogicalExpr&>(e);
        if (l.op == LogicalOp::And) return "(" + cond(*l.left) + " && " + cond(*l.right) + ")";
        if (l.op == LogicalOp::Or) return "(" + cond(*l.left) + " || " + cond(*l.right) + ")";
    } else if (e.kind == NodeKind::UnaryExpr) {
        const auto& u = static_cast<const UnaryExpr&>(e);
        if (u.op == UnaryOp::Not) return "(! " + cond(*u.operand) + ")";
    }
    // A statically boolean CP3 condition already has JS truthiness semantics.
    // Keeping comparisons as native C++ bools avoids wrapping counted-loop
    // tests in cp3_truthy(), which can hide their induction pattern from the
    // C++ optimizer and block loop transformations.
    if (effectiveType(e).isBoolean()) return expr(e);
    // A number-backed enum value does not promote to a number in C++, so
    // the truthiness test reads the underlying value.
    if (info(e).shape == Shape::Enum) {
        return "cp3_truthy(static_cast<double>(" + expr(e) + "))";
    }
    return "cp3_truthy(" + expr(e) + ")";
}

// The condition text for a parenthesizing test site (an if/while/do-while/for
// header): cond() with one redundant paren pair around a comparison dropped,
// so a bare comparison prints as `if (depth == 0)` instead of `if ((depth == 0))`
// (-Wparentheses-equality). The embedded text cannot escape its context: the
// pair dropped here is the pair the comparison emitter put around the whole
// comparison. String literals inside the comparison may carry unmatched
// parens, which only keeps the parens, never breaks the drop.
std::string Generator::condCondition(const Expr& e) {
    std::string text = cond(e);
    if (e.kind != NodeKind::BinaryExpr) return text;
    if (!isComparisonOp(static_cast<const BinaryExpr&>(e).op)) return text;
    const std::size_t size = text.size();
    if (size < 2 || text.front() != '(' || text.back() != ')') return text;
    int depth = 0;
    for (std::size_t i = 0; i < size; ++i) {
        const char ch = text[i];
        if (ch == '(') {
            ++depth;
        } else if (ch == ')') {
            --depth;
            if (depth == 0 && i + 1 != size) return text;
        }
    }
    return text.substr(1, size - 2);
}

std::string Generator::emitStringAddition(const BinaryExpr& b) {
    std::vector<const Expr*> parts;
    auto collect = [&](auto&& self, const Expr& part) -> void {
        if (part.kind == NodeKind::BinaryExpr) {
            const auto& sub = static_cast<const BinaryExpr&>(part);
            if (sub.op == BinaryOp::Add && sub.left && sub.right &&
                info(*sub.left).shape == Shape::String &&
                info(*sub.right).shape == Shape::String) {
                self(self, *sub.left);
                self(self, *sub.right);
                return;
            }
        }
        parts.push_back(&part);
    };
    collect(collect, *b.left);
    collect(collect, *b.right);

    const auto isPlainRead = [](const Expr& part) {
        return part.kind == NodeKind::StringLiteral ||
               part.kind == NodeKind::Identifier;
    };
    if (parts.size() == 2) {
        const std::string left = expr(*b.left);
        const std::string right = expr(*b.right);
        if (isPlainRead(*b.left) && isPlainRead(*b.right)) {
            return "(std::string(" + left + ") + " + right + ")";
        }
        needsString_ = true;
        return "::cp3::runtime::strings::appendPair({std::string(" + left +
               "), " + right + "})";
    }

    // Braced initialization evaluates the leaves in source order. Snapshot
    // borrowed operands before a later expression can reassign their storage.
    const auto lastPossibleEffect = std::find_if(parts.rbegin(), parts.rend(),
        [&](const Expr* part) { return !isPlainRead(*part); }).base();
    needsString_ = true;
    std::string call = "::cp3::runtime::strings::concatViews({";
    for (auto it = parts.begin(); it != parts.end(); ++it) {
        if (it != parts.begin()) call += ", ";
        const Expr& part = **it;
        if (part.kind == NodeKind::StringLiteral) {
            call += cppStringLiteral(static_cast<const StringLiteral&>(part).value);
        } else {
            const std::string value = expr(part);
            if (lastPossibleEffect != parts.begin() && it < lastPossibleEffect - 1) {
                call += "std::string(" + value + ")";
            } else {
                call += value;
            }
        }
    }
    return call + "})";
}

std::string Generator::emitBinary(const BinaryExpr& b) {
    if (b.op == BinaryOp::Instanceof) return emitInstanceof(b);
    // A comparison may lower a `%` operand without the `-0.0` bail (exprCmp).
    const bool cmp = isComparisonOp(b.op);
    const CppInfo L = info(*b.left);
    const CppInfo R = info(*b.right);
    if (b.op == BinaryOp::Add &&
        L.shape == Shape::String && R.shape == Shape::String) {
        // An arm-(e) union expectation (e.g. a union-typed function return
        // leaking through the body) must not wrap the operands: they are
        // plain strings here, not union values.
        const std::optional<Type> savedExpected = expected_;
        const bool generalExpected =
            expected_ && generalUnionTarget(*expected_).active;
        if (generalExpected) expected_.reset();
        std::string text = emitStringAddition(b);
        if (generalExpected) expected_ = savedExpected;
        return text;
    }
    // Same guard for the general operand emission below: a comparison or
    // arithmetic operand is the value it is, never the leaked expectation.
    const std::optional<Type> savedExpected = expected_;
    const bool generalExpected =
        expected_ && generalUnionTarget(*expected_).active;
    if (generalExpected) expected_.reset();
    std::string lhs = cmp ? exprCmp(*b.left) : expr(*b.left);
    std::string rhs = cmp ? exprCmp(*b.right) : expr(*b.right);
    if (generalExpected) expected_ = savedExpected;
    // A bare `enum class` does not participate in arithmetic (spec 04).
    // A non-relational operand of enum shape lowers through its underlying
    // value; the relational ops compare two one-typed enums directly and
    // keep the native C++ form.
    if (!cmp) {
        if (L.shape == Shape::Enum) lhs = "static_cast<double>(" + lhs + ")";
        if (R.shape == Shape::Enum) rhs = "static_cast<double>(" + rhs + ")";
    }
    // In a native expression an in-range integral literal is an integer
    // token, not a double: `n / 2` must stay integer division, `n % 2` must
    // compile, and `n < 1e15` must compare at full width. A fractional
    // literal keeps its double spelling (the expression is then `number`).
    if (L.shape == Shape::Native || R.shape == Shape::Native) {
        if (const auto k = integralLiteralValue(*b.left); k && !L.type.isNative()) {
            lhs = std::to_string(*k);
        }
        if (const auto k = integralLiteralValue(*b.right);
            k && !R.type.isNative()) {
            rhs = std::to_string(*k);
        }
    }

    // Native integer arithmetic is checked: overflow and division by zero
    // throw a cp3 Error instead of wrapping (unsigned) or invoking undefined
    // behaviour (signed). The semantic result type is the usual-arithmetic
    // common type, so a promoted `u8 + u8` is checked as `i32`.
    const Type resultType = effectiveType(b);
    if (L.shape == Shape::Native || R.shape == Shape::Native) {
        const char* fn = nullptr;
        switch (b.op) {
            case BinaryOp::Add: fn = "add"; break;
            case BinaryOp::Subtract: fn = "sub"; break;
            case BinaryOp::Multiply: fn = "mul"; break;
            case BinaryOp::Divide: fn = "div"; break;
            case BinaryOp::Modulo: fn = "mod"; break;
            default: break;
        }
        if (fn != nullptr && isNativeInteger(resultType)) {
            const CppInfo resultInfo = info(b);
            if (resultInfo.representable) {
                // `x / K` / `x % K` with a compile-time K needs no checked
                // call: the divisor is proven non-zero (and, for a signed
                // result, not -1, the INT_MIN / -1 case checked::div/mod
                // trap) and representable in the result type, so the plain
                // operator computes the same quotient/remainder. K resolves
                // exactly as in modCall (int_mode.cpp): an integral literal,
                // or an identifier bound by sema to a collected numeric
                // const. Anything else keeps the checked spelling.
                if (b.op == BinaryOp::Divide || b.op == BinaryOp::Modulo) {
                    std::optional<std::int64_t> divisor =
                        integralLiteralValue(*b.right);
                    const bool literalDivisor = divisor.has_value();
                    if (!divisor &&
                        b.right->kind == NodeKind::Identifier) {
                        const auto binding =
                            sema_.resolvedBindings.find(b.right->nodeId);
                        if (binding != sema_.resolvedBindings.end()) {
                            const auto value = numericConstBindings_.find(
                                binding->second);
                            if (value != numericConstBindings_.end() &&
                                std::isfinite(value->second) &&
                                std::floor(value->second) == value->second &&
                                value->second >= -9007199254740991.0 &&
                                value->second <= 9007199254740991.0) {
                                divisor = static_cast<std::int64_t>(
                                    value->second);
                            }
                        }
                    }
                    const NativeTypeInfo* row = nativeById(resultType.name);
                    if (divisor && *divisor != 0 && row != nullptr &&
                        nativeCanRepresentLiteral(
                            resultType, static_cast<double>(*divisor)) &&
                        !(row->isSigned && *divisor == -1)) {
                        const char* op =
                            b.op == BinaryOp::Divide ? "/" : "%";
                        const std::string divisorText =
                            literalDivisor ? std::to_string(*divisor) : rhs;
                        // A top-int64 register read spells as a double cast
                        // (`static_cast<double>(cp3_i64v_N)`); the plain
                        // operator needs the integer-domain alias (`%` does
                        // not exist on double, `/` would not truncate).
                        return "(" +
                               integerDomainText(lhs, topInt64Bindings_) +
                               " " + op + " " +
                               integerDomainText(divisorText,
                                                 topInt64Bindings_) +
                               ")";
                    }
                }
                // Counted-loop condition proof (support/int/loop_proof):
                // the head test proves this `x + 1` / `x - 1` cannot
                // overflow, so the plain operator computes the same value.
                if ((b.op == BinaryOp::Add || b.op == BinaryOp::Subtract) &&
                    loopProvenNoOverflow_.count(b.nodeId) != 0) {
                    return "(" +
                           integerDomainText(lhs, topInt64Bindings_) +
                           (b.op == BinaryOp::Add ? " + " : " - ") +
                           integerDomainText(rhs, topInt64Bindings_) + ")";
                }
                return "::cp3::runtime::checked::" + std::string(fn) + "<" +
                       resultInfo.cpp + ">(" + lhs + ", " + rhs + ")";
            }
        }
    }

    if (auto native = nativeBinaryText(b, L, R, lhs, rhs)) return *native;

    switch (b.op) {
        case BinaryOp::Add:
            if (L.shape == Shape::String || R.shape == Shape::String) {
                return "(std::string(" + lhs + ") + " + rhs + ")";
            }
            return "(" + lhs + " + " + rhs + ")";
        case BinaryOp::Subtract:
        case BinaryOp::Multiply:
        case BinaryOp::Divide: {
            const char* op = binaryOpSpelling(b.op);
            return "(" + lhs + " " + op + " " + rhs + ")";
        }
        case BinaryOp::Modulo:
            return modCall(lhs, *b.right, rhs);
        case BinaryOp::Power:
            return "std::pow(" + lhs + ", " + rhs + ")";
        case BinaryOp::BitAnd:
            return "::cp3::runtime::bitwise::band(" + lhs + ", " + rhs + ")";
        case BinaryOp::BitOr:
            return "::cp3::runtime::bitwise::bor(" + lhs + ", " + rhs + ")";
        case BinaryOp::BitXor:
            return "::cp3::runtime::bitwise::bxor(" + lhs + ", " + rhs + ")";
        case BinaryOp::ShiftLeft:
            return "::cp3::runtime::bitwise::shl(" + lhs + ", " + rhs + ")";
        case BinaryOp::ShiftRight:
            return "::cp3::runtime::bitwise::shr(" + lhs + ", " + rhs + ")";
        case BinaryOp::UnsignedShiftRight:
            return "::cp3::runtime::bitwise::ushr(" + lhs + ", " + rhs + ")";
        case BinaryOp::LessThan:
        case BinaryOp::GreaterThan:
        case BinaryOp::LessThanEqual:
        case BinaryOp::GreaterThanEqual: {
            const char* op = binaryOpSpelling(b.op);
            if (L.shape == Shape::String || R.shape == Shape::String) {
                return "(std::string(" + lhs + ") " + op + " " + rhs + ")";
            }
            return "(" + lhs + " " + op + " " + rhs + ")";
        }
        case BinaryOp::Equal:
        case BinaryOp::NotEqual:
        case BinaryOp::StrictEqual:
        case BinaryOp::StrictNotEqual:
            return emitEquality(b, L, R, lhs, rhs);
        case BinaryOp::In:
            return emitInOperator(b);
        case BinaryOp::Instanceof:
            return emitInstanceof(b);
    }
    return "false";
}

// `key in container`: the container is a Map (a key lookup), a Set (a value
// lookup), an array or a typed view (an index in range) or a fixed-shape
// object (a known field). The spec bans `for...in` over a plain object (its
// keys are known at compile time), so the object form answers from the shape:
// a literal key that names a field is in the object, any other key is not.
std::string Generator::emitInOperator(const BinaryExpr& b) {
    if (!b.left || !b.right) return "false";
    const Type container = effectiveType(*b.right);
    const CppInfo key = info(*b.left);
    switch (classify(container).shape) {
        case Shape::Collections: {
            // A Map looks the key up, a Set the value.
            if (container.parts.empty()) break;
            const CppInfo element = classify(container.parts.front());
            if (!element.representable || !isPrimitiveShape(element.shape)) break;
            if (key.shape != element.shape) {
                reportTypeError(*b.left,
                                "the 'in' operator needs a key of type '" +
                                    element.cpp + "'");
                return "false";
            }
            needsCollections_ = true;
            return "(" + expr(*b.right) + ")->has(" + expr(*b.left) + ")";
        }
        case Shape::Array:
        case Shape::TypedArray: {
            // An index in range: the array's length is the bound.
            if (key.shape != Shape::Number) {
                reportTypeError(*b.left,
                                "the 'in' operator over an array needs a "
                                "number index");
                return "false";
            }
            noteFamilyUse(*b.right);
            const std::string recv = expr(*b.right);
            const std::string index = expr(*b.left);
            const std::string bound =
                (classify(container).shape == Shape::TypedArray)
                    ? "static_cast<double>(" + recv + "->length)"
                    : "static_cast<double>(" + recv + "->size())";
            return "((" + index + " >= 0.0) && (" + index + " < " + bound +
                   "))";
        }
        case Shape::Object: {
            const std::string answer = emitInObject(b, container);
            if (!answer.empty()) return answer;
            break;
        }
        default:
            break;
    }
    reportTypeError(b, "the 'in' operator needs a Map, Set, array or object on "
                       "the right");
    return "false";
}

// `"name" in object`: a fixed-shape object's fields are known at compile
// time, so the answer is the field's presence. The spec bans `for...in` over
// a plain object (its keys are known), so only a literal key can name one;
// "" when the receiver is not a value shape the emitter knows.
std::string Generator::emitInObject(const BinaryExpr& b, const Type& container) {
    if (b.left->kind != NodeKind::StringLiteral) {
        reportTypeError(*b.left,
                        "the 'in' operator over an object needs a literal key");
        return "false";
    }
    const std::string name = static_cast<const StringLiteral&>(*b.left).value;
    std::string structName;
    std::vector<ObjectField> fields;
    if (!objectShapeOf(container, structName, fields)) return std::string();
    for (const ObjectField& field : fields) {
        if (field.name == name) return "true";
    }
    return "false";
}

std::string Generator::emitInstanceof(const BinaryExpr& b) {
    if (!b.left || !b.right || b.right->kind != NodeKind::Identifier) {
        reportTypeError(b, "the right operand of 'instanceof' must be a class name");
        return "false";
    }
    const std::string targetName =
        static_cast<const Identifier&>(*b.right).name;
    ModelRegistry& reg = ModelRegistry::get();
    const ClassModel* target = reg.classByName(targetName);
    if (target == nullptr) {
        reportTypeError(*b.right,
                        "the right operand of 'instanceof' must be a class name");
        return "false";
    }
    if (target->builtin) {
        if (targetName != "Buffer") {
            return "cp3_error_instanceof<" + target->cpp + ">(" + expr(*b.left) + ")";
        }
        return "cp3_truthy(" + expr(*b.left) + ")";
    }
    const Type lt = effectiveType(*b.left);
    if (lt.kind == TypeKind::Null || lt.kind == TypeKind::Undefined) {
        return "false";
    }
    bool optional = lt.kind == TypeKind::Nullable;
    const Type* inner = nullptr;
    if (lt.kind == TypeKind::Nullable && !lt.parts.empty()) {
        inner = &lt.parts.front();
    } else if (lt.kind == TypeKind::Union) {
        int values = 0;
        for (const Type& part : lt.parts) {
            if (part.kind == TypeKind::Null ||
                part.kind == TypeKind::Undefined) {
                continue;
            }
            ++values;
            inner = &part;
        }
        if (values == 1) optional = true;
    }
    if (!(lt.kind == TypeKind::Class || lt.kind == TypeKind::Unknown ||
          lt.kind == TypeKind::Error || optional)) {
        return "false";
    }
    if (optional && (inner == nullptr || inner->kind != TypeKind::Class)) {
        return "false";
    }
    const ClassModel* leftModel =
        classModelOf(optional && inner != nullptr ? *inner : lt);
    if (leftModel != nullptr && leftModel->builtin) return "false";

    std::vector<std::string> ids;
    for (ClassModel* cm : reg.allClasses()) {
        if (cm == nullptr || cm->builtin) continue;
        const ClassModel* k = cm;
        bool matches = false;
        int guard = 0;
        while (k != nullptr && guard++ < 64) {
            if (k->name == targetName) {
                matches = true;
                break;
            }
            k = k->baseName.empty() ? nullptr : reg.classByName(k->baseName);
        }
        if (matches) ids.push_back(std::to_string(cm->typeId) + "u");
    }
    if (ids.empty()) return "false";
    // Slice A declaration/assignment narrowing can type this read as the
    // bare class (`let v: Dog | null = new Dog()` narrows `v` to `Dog`)
    // while the binding still holds the optional wrapper. emitIdentifier
    // unwraps only primitives for such a read, so the emitted value is
    // still `OptionalHandle<Ref<Dog>>` and the bare test would instantiate
    // `classTypeId<OptionalHandle<...>>`. Test the held handle instead.
    // Single-member storage only (mirroring emitMemberRead): a multi-member
    // variant storage already unwraps via `std::get` in emitIdentifier.
    bool storageWrapped = false;
    if (!optional && b.left->kind == NodeKind::Identifier) {
        const auto& idNode = static_cast<const Identifier&>(*b.left);
        if (const auto binding = lookup(idNode.name)) {
            const CppInfo storage = classify(binding->type);
            if (storage.shape == Shape::Optional ||
                isOptionalSpelling(storage.cpp)) {
                const Type stored = stripNullish(binding->type);
                if (!stored.isUnknown() && !stored.isNullish() &&
                    !stored.isUnion() && !stored.isNullable() &&
                    classify(stored).shape == Shape::ClassRef) {
                    storageWrapped = true;
                }
            }
        }
    }
    std::string check;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i != 0) check += " || ";
        check += std::string("::cp3::runtime::classTypeId(") +
                 ((optional || storageWrapped) ? "*cp3_obj" : "cp3_obj") +
                 ") == " + ids[i];
    }
    const std::string object = expr(*b.left);
    if (object.empty()) return "false";
    const std::string guard = optional ? "cp3_obj.has_value()"
                                       : "cp3_obj != nullptr";
    return "([&]() { auto cp3_obj = " + object + "; return " + guard +
           " && (" + check + "); }())";
}

// Native (`r_'...'` / `c_'...'`) integral operators keep the raw C++ operator:
// `%` stays an integer remainder (never std::fmod), and the bitwise/shift
// forms run at the declared width instead of the ToInt32 number path.
std::optional<std::string> Generator::nativeBinaryText(
    const BinaryExpr& b, const CppInfo& L, const CppInfo& R,
    const std::string& lhs, const std::string& rhs) {
    if (L.shape != Shape::Native && R.shape != Shape::Native) {
        return std::nullopt;
    }
    if (b.op == BinaryOp::Modulo) {
        const bool nativePair = L.shape == Shape::Native &&
                                R.shape == Shape::Native;
        const bool literalPair =
            (L.shape == Shape::Native &&
             integralLiteralValue(*b.right).has_value()) ||
            (R.shape == Shape::Native &&
             integralLiteralValue(*b.left).has_value());
        if (nativePair || literalPair) {
            // Same top-int64 double-cast hazard as the emitBinary shortcut:
            // the plain `%` needs the integer-domain alias operand.
            return "(" + integerDomainText(lhs, topInt64Bindings_) + " % " +
                   integerDomainText(rhs, topInt64Bindings_) + ")";
        }
        return std::nullopt;  // mixed native/number `%`: sema reports CP3406
    }
    const char* op = nullptr;
    switch (b.op) {
        case BinaryOp::BitAnd: op = "&"; break;
        case BinaryOp::BitOr: op = "|"; break;
        case BinaryOp::BitXor: op = "^"; break;
        case BinaryOp::ShiftLeft: op = "<<"; break;
        case BinaryOp::ShiftRight: op = ">>"; break;
        default: return std::nullopt;
    }
    return "(" + lhs + " " + op + " " + rhs + ")";
}

std::string Generator::emitLogical(const LogicalExpr& l) {
    if (l.op == LogicalOp::Nullish) {
        return emitNullish(l);
    }
    const CppInfo L = info(*l.left);
    const CppInfo R = info(*l.right);
    if (!L.representable || !R.representable || L.shape == Shape::Unsupported ||
        R.shape == Shape::Unsupported || L.cpp != R.cpp) {
        // Mixed operand types: the result is the union of the two operand
        // types, spelled through the value model (detail/expr_mixed.h).
        detail::MixedBranches m;
        m.left = L;
        m.right = R;
        m.whole = info(l);
        m.leftText = expr(*l.left);
        m.rightText = expr(*l.right);
        m.conditionText = "true";
        if (const std::string mixed =
                detail::mixedLogical(m, l.op == LogicalOp::And);
            !mixed.empty()) {
            return mixed;
        }
        reportTypeError(l, "logical operator operands have no common C++ type");
        return "0.0";
    }
    const std::string lhs = expr(*l.left);
    const std::string rhs = expr(*l.right);
    // A bare `enum class` does not promote in C++: the truthiness test reads
    // the underlying value, and the arm keeps the enum itself.
    const std::string truthy =
        L.shape == Shape::Enum ? "cp3_truthy(static_cast<double>(cp3_l))"
                               : "cp3_truthy(cp3_l)";
    if (l.op == LogicalOp::And) {
        return "([&]{ auto cp3_l = (" + lhs + "); return " + truthy + " ? (" + rhs +
               ") : cp3_l; }())";
    }
    return "([&]{ auto cp3_l = (" + lhs + "); return " + truthy + " ? cp3_l : (" + rhs +
           "); }())";
}

// Keep the source spelling of a literal until the target width is known.
// A contextual type must not leak into operands of compound expressions.
std::string Generator::exprWithIntegerLiteralTarget(const Expr& e, const Type& target) {
    if (!isNativeInteger(target)) return expr(e);
    if (e.kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(e);
        if (unary.op != UnaryOp::Negate || !unary.operand ||
            unary.operand->kind != NodeKind::NumberLiteral) return expr(e);
    } else if (e.kind != NodeKind::NumberLiteral) {
        return expr(e);
    }
    const auto saved = expected_;
    expected_ = target;
    const std::string text = expr(e);
    expected_ = saved;
    return text;
}

std::string Generator::emitNullish(const LogicalExpr& l) {
    const CppInfo L = info(*l.left);
    const CppInfo R = info(*l.right);
    const std::string lhs = expr(*l.left);
    // A floating-point fallback would promote the entire C++ conditional,
    // rounding even a present 64-bit value. Use the joined integer width.
    const std::string rhs = exprWithIntegerLiteralTarget(*l.right, effectiveType(l));

    // A statically nullish left side (`null ?? x`) never produces a value: the
    // result is the right operand; the left is evaluated only for side effects.
    if (L.shape == Shape::Null || L.shape == Shape::Undefined) {
        return "((" + lhs + "), (" + rhs + "))";
    }
    // `x ?? <nullish>` is `x` (with x evaluated exactly once).
    if (R.shape == Shape::Null || R.shape == Shape::Undefined) {
        return "(" + lhs + ")";
    }
    if (L.shape == Shape::Optional) {
        return "([&]{ auto cp3_l = (" + lhs +
               "); return cp3_l.has_value() ? *cp3_l : (" + rhs + "); }())";
    }
    if (L.shape == Shape::Maybe) {
        return "([&]{ auto cp3_l = (" + lhs +
               "); return cp3_l.hasValue() ? cp3_l.value() : (" + rhs + "); }())";
    }
    // A narrowed left whose sema type is the inner value while the emitted
    // text is still wrapper-shaped: dropping the fallback would hand the
    // whole wrapper to a plain slot (or compare an empty optional against
    // the fallback type). Two narrowed shapes reach here:
    //  - an identifier binding declared optional whose narrowed inner type
    //    is a handle (emitIdentifier unwraps only primitives, so a handle
    //    read is still the storage wrapper), and
    //  - an optional-chained member (`x?.y ?? z`) that emitMemberRead
    //    lowered to its optional-returning lambda (a flow-collapsed chain
    //    lowers to a plain read instead and keeps the drop, correctly,
    //    because the receiver is proven non-null there).
    bool storageOptional = false;
    bool storageMaybe = false;
    if (l.left->kind == NodeKind::Identifier) {
        const auto& idNode = static_cast<const Identifier&>(*l.left);
        if (const auto binding = lookup(idNode.name)) {
            const CppInfo bi = classify(binding->type);
            const bool biOptional = bi.shape == Shape::Optional ||
                                    bi.shape == Shape::Maybe ||
                                    isOptionalSpelling(bi.cpp);
            bool primitiveNarrowed = false;
            if (const Type* nt = sema_.typeOf(l.left->nodeId);
                nt && !nt->isUnknown() && !nt->isError() && !nt->isNullish() &&
                !nt->isNullable() && !nt->isUnion()) {
                const CppInfo ni = classify(*nt);
                primitiveNarrowed = isPrimitiveShape(ni.shape) ||
                                    ni.shape == Shape::Enum;
            }
            if (biOptional && !primitiveNarrowed) {
                storageOptional = true;
                storageMaybe = bi.shape == Shape::Maybe;
            }
        }
    } else if (l.left->kind == NodeKind::MemberExpr &&
               static_cast<const MemberExpr&>(*l.left).optional) {
        if (lhs.rfind("([&]() -> std::optional<", 0) == 0 ||
            lhs.rfind("([&]() -> ::cp3::runtime::OptionalHandle<", 0) == 0 ||
            lhs.rfind("([&]() -> cp3::runtime::OptionalHandle<", 0) == 0) {
            storageOptional = true;
        } else if (lhs.rfind("([&]() -> cp3::runtime::Maybe<", 0) == 0) {
            storageOptional = true;
            storageMaybe = true;
        }
    }
    if (storageOptional) {
        return storageMaybe
                   ? "([&]{ auto cp3_l = (" + lhs +
                         "); return cp3_l.hasValue() ? cp3_l.value() : (" +
                         rhs + "); }())"
                   : "([&]{ auto cp3_l = (" + lhs +
                         "); return cp3_l.has_value() ? *cp3_l : (" + rhs +
                         "); }())";
    }
    return "(" + lhs + ")";
}

std::string Generator::emitUnary(const UnaryExpr& u) {
    switch (u.op) {
        case UnaryOp::Not:
            return "(! " + cond(*u.operand) + ")";
        case UnaryOp::Negate: {
            // A negated literal into an arm-(e) union picks its alternative
            // with the sign applied (the operand alone would not fit a
            // signed width whose magnitude it exceeds).
            if (u.operand && u.operand->kind == NodeKind::NumberLiteral &&
                expected_) {
                if (const GeneralUnionTarget gt = generalUnionTarget(*expected_);
                    gt.active) {
                    const auto& literal =
                        static_cast<const NumberLiteral&>(*u.operand);
                    if (std::string text = generalNumberLiteralText(
                            gt, "-" + literal.raw, -literal.value);
                        !text.empty()) {
                        return text;
                    }
                    // No alternative represents it: emit the plain negated
                    // operand with the union expectation cleared, so the
                    // operand literal is not itself wrapped.
                    const std::optional<Type> saved = expected_;
                    expected_.reset();
                    std::string text = "(-(" + expr(*u.operand) + "))";
                    expected_ = saved;
                    return text;
                }
            }
            // `-9223372036854775808` as an i64: the positive magnitude does
            // not fit the target, so the exact spelling belongs to the unary
            // expression, not to its operand.
            if (u.operand && u.operand->kind == NodeKind::NumberLiteral &&
                expected_ && isNativeInteger(*expected_)) {
                const auto& literal =
                    static_cast<const NumberLiteral&>(*u.operand);
                const std::string exact = nativeIntegerLiteralText(
                    "-" + literal.raw, *expected_);
                if (!exact.empty()) return exact;
            }
            const Type result = effectiveType(u);
            if (isNativeInteger(result) && u.operand) {
                const CppInfo target = classify(result);
                if (target.representable) {
                    return "::cp3::runtime::checked::neg<" + target.cpp +
                           ">(" + expr(*u.operand) + ")";
                }
            }
            return "(-(" + expr(*u.operand) + "))";
        }
        case UnaryOp::Plus: {
            if (u.operand && u.operand->kind == NodeKind::NumberLiteral &&
                expected_) {
                if (const GeneralUnionTarget gt = generalUnionTarget(*expected_);
                    gt.active) {
                    const auto& literal =
                        static_cast<const NumberLiteral&>(*u.operand);
                    if (std::string text = generalNumberLiteralText(
                            gt, literal.raw, literal.value);
                        !text.empty()) {
                        return text;
                    }
                    const std::optional<Type> saved = expected_;
                    expected_.reset();
                    std::string text = "(+(" + expr(*u.operand) + "))";
                    expected_ = saved;
                    return text;
                }
            }
            return "(+(" + expr(*u.operand) + "))";
        }
        case UnaryOp::BitNot:
            // Native integers keep `~` (no ToInt32 truncation).
            if (info(*u.operand).shape == Shape::Native) {
                return "(~(" + expr(*u.operand) + "))";
            }
            return "::cp3::runtime::bitwise::bnot(" + expr(*u.operand) + ")";
        case UnaryOp::Void:
            return "((void)(" + expr(*u.operand) + "), cp3::runtime::undefined)";
        case UnaryOp::Typeof:
            return emitTypeof(u);
        default:
            reportTypeError(u, "this unary operator has no C++ lowering");
            return "0.0";
    }
}

std::string Generator::emitUpdate(const UpdateExpr& u) {
    if (u.operand->kind != NodeKind::Identifier) {
        return emitUpdateTarget(u);
    }
    const auto& id = static_cast<const Identifier&>(*u.operand);
    const auto binding = lookup(id.name);
    const std::string target = (binding && binding->global)
                                   ? moduleRef(id.name)
                                   : mapIdent(id.name);
    if (binding && binding->cell) {
        // A shared cell: `x++` / `++x` through `set`, keeping the JS result
        // (postfix observes the old value, prefix the new one).
        const char* delta = u.op == UpdateOp::Increment ? "+" : "-";
        std::string out = "([&]{ auto cp3_o = " + target + ".get(); " + target +
                          ".set(cp3_o " + delta + " 1.0); return ";
        out += u.prefix ? (target + ".get();") : "cp3_o;";
        out += " }())";
        return out;
    }
    const CppInfo T = info(*u.operand);
    if (T.shape == Shape::Native && isNativeInteger(T.type)) {
        const char* fn = u.op == UpdateOp::Increment ? "add" : "sub";
        // Counted-loop condition proof (support/int/loop_proof): a proven
        // `x++`/`x--` step cannot overflow, so the plain +/- 1 computes the
        // same next value the checked helper would return.
        const std::string next =
            loopProvenNoOverflow_.count(u.nodeId) != 0
                ? "(" + target +
                      (u.op == UpdateOp::Increment ? " + 1)" : " - 1)")
                : "::cp3::runtime::checked::" + std::string(fn) + "<" +
                      T.cpp + ">(" + target + ", 1)";
        if (u.prefix) return "(" + target + " = " + next + ")";
        return "([&]{ auto cp3_o = " + target + "; " + target + " = " + next +
               "; return cp3_o; }())";
    }
    if (u.op == UpdateOp::Increment) {
        return u.prefix ? "(++" + target + ")" : "(" + target + "++)";
    }
    return u.prefix ? "(--" + target + ")" : "(" + target + "--)";
}

// The C++ lvalue of a member write target (a field of a value shape or of a
// class) plus the field's cp3 type; false when the member is not a writable
// field (a method, a weak link, a static or an accessor).
bool Generator::memberFieldTarget(const MemberExpr& m, std::string& lvalue,
                                   Type& fieldType) {
    if (!m.object) return false;
    const Type receiver = effectiveType(*m.object);
    // A value shape (`$o{...}`): the field is a member of the generated
    // struct behind the handle.
    Type object;
    bool optional = false;
    if (objectReceiver(receiver, object, optional) && !optional) {
        std::string structName;
        std::vector<ObjectField> fields;
        if (objectShapeOf(object, structName, fields)) {
            for (const ObjectField& field : fields) {
                if (field.name != m.property) continue;
                lvalue = "((" + expr(*m.object) + ")->" +
                         mapIdent(m.property) + ")";
                fieldType = field.type;
                return true;
            }
        }
    }
    // A class instance: the field is a member of the class handle's struct.
    const ClassModel* cm = classModelOf(stripNullish(receiver));
    if (cm == nullptr) return false;
    const ClassMemberModel* member =
        findClassMemberChain(*cm, m.property, nullptr);
    if (member == nullptr || member->isMethod || member->isStatic ||
        member->isWeak) {
        return false;
    }
    lvalue = "((" + expr(*m.object) + ")->" + mapIdent(m.property) + ")";
    fieldType = member->type;
    return true;
}

// `o.a++`, `a[i]++`: the target's value changes by one. The expression yields
// the old value (postfix) or the new one (prefix), and the target is read and
// written exactly once.
std::string Generator::emitUpdateTarget(const UpdateExpr& u) {
    const Expr& operand = *u.operand;
    if (operand.kind == NodeKind::MemberExpr) {
        return emitUpdateMember(u, static_cast<const MemberExpr&>(operand));
    }
    if (operand.kind == NodeKind::IndexExpr) {
        return emitUpdateIndex(u, static_cast<const IndexExpr&>(operand));
    }
    // A call result or a `new` expression: not a value a program can write to
    // (the same rule the assignment target check states).
    reportTypeError(u, "invalid update target: assign to a name, a property "
                       "or an index");
    return "0.0";
}

// `o.a++`: the field of a value shape or of a class.
std::string Generator::emitUpdateMember(const UpdateExpr& u,
                                         const MemberExpr& m) {
    const char* op = u.op == UpdateOp::Increment ? "+" : "-";
    const char* amount = "1";
    std::string lvalue;
    Type fieldType;
    if (!memberFieldTarget(m, lvalue, fieldType)) {
        reportTypeError(u, "cannot update this property");
        return "0.0";
    }
    const CppInfo field = classify(fieldType);
    if (field.shape != Shape::Number && field.shape != Shape::Native) {
        reportTypeError(u, "cannot increment a value that is not a number");
        return "0.0";
    }
    const std::string step = lvalue + " " + op + "= " + amount;
    if (u.prefix) return "(" + step + ")";
    return "([&]{ const auto cp3_old = " + lvalue + "; " + step +
           "; return cp3_old; }())";
}

// `a[i]++`: an element of a regular array or of a typed view.
std::string Generator::emitUpdateIndex(const UpdateExpr& u,
                                        const IndexExpr& ix) {
    const char* op = u.op == UpdateOp::Increment ? "+" : "-";
    const char* amount = "1";
    if (!ix.object || !ix.index) {
        reportTypeError(u, "cannot update this element");
        return "0.0";
    }
    Type receiver = effectiveType(*ix.object);
    if (receiver.isLiteral()) receiver = receiver.literalBaseType();
    // Record<string, V> / Map<string, V> update: read-modify-write through
    // the `get`/`set` member-call forms, with receiver and key bound once.
    // A missing key reads as undefined, so the arithmetic starts from NaN
    // (JS `undefined + 1 === NaN`), exactly as a plain `r[k] + 1` would.
    if (isStringKeyMap(receiver)) {
        const CppInfo vc = classify(receiver.parts[1]);
        if (vc.shape != Shape::Number && vc.shape != Shape::Native) {
            reportTypeError(u, "cannot increment an element that is not a "
                               "number");
            return "0.0";
        }
        needsCollections_ = true;
        // Native integers use the checked helper, like the identifier path.
        const std::string step = (vc.shape == Shape::Native)
            ? (std::string("::cp3::runtime::checked::") +
               (u.op == UpdateOp::Increment ? "add" : "sub") + "<" + vc.cpp +
               ">(cp3_old, 1)")
            : ("(cp3_old " + std::string(op) + " " + amount + ")");
        const std::string fallback = (vc.shape == Shape::Native)
            ? "0"
            : "std::numeric_limits<double>::quiet_NaN()";
        const std::string recvText = expr(*ix.object);
        const std::string keyText = expr(*ix.index);
        const std::string head =
            "([&]{ auto cp3_m = " + recvText + "; auto cp3_k = " + keyText +
            "; auto cp3_o = cp3_m->get(cp3_k); auto cp3_old = cp3_o.value_or(" +
            fallback + "); auto cp3_new = " + step +
            "; cp3_m->set(cp3_k, cp3_new); return ";
        return head + (u.prefix ? "cp3_new;" : "cp3_old;") + " }())";
    }
    const CppInfo shape = classify(receiver);
    const std::string recv = expr(*ix.object);
    const std::string index = indexOperandText(*ix.index);
    // The read and the write, with the receiver and the index bound once.
    std::string read;
    std::string write;
    if (shape.shape == Shape::TypedArray) {
        const char* tag = familyTag(receiver.name);
        if (tag == nullptr) {
            reportTypeError(u, "cannot update this element");
            return "0.0";
        }
        needsTypedArray_ = true;
        const std::string view = "::cp3::runtime::" + std::string(tag);
        read = "::cp3::runtime::typedArrayAtChecked<" + view +
               ">(cp3_recv, cp3_idx)";
        write = "::cp3::runtime::typedArrayWriteAt<" + view +
                ">(cp3_recv, cp3_idx, ";
    } else if (receiver.kind == TypeKind::Array) {
        CppInfo element;
        if (!arrayElementInfo(arrayElemOf(receiver), element)) {
            reportTypeError(u, "cannot update this element");
            return "0.0";
        }
        if (element.shape != Shape::Number && element.shape != Shape::Native) {
            reportTypeError(u, "cannot increment an element that is not a "
                               "number");
            return "0.0";
        }
        needsTypedArray_ = true;
        read = "::cp3::runtime::arrayAt<" + element.cpp +
               ">(cp3_recv, cp3_idx)";
        write = "::cp3::runtime::arrayWriteAt<" + element.cpp +
                ">(cp3_recv, cp3_idx, ";
    } else {
        reportTypeError(u, "cannot update this element");
        return "0.0";
    }
    const std::string head = "([&]{ auto&& cp3_recv = " + recv +
                             "; const double cp3_idx = " + index + "; ";
    const std::string step = std::string("(cp3_old ") + op + " " + amount + ")";
    if (u.prefix) {
        return head + "const auto cp3_old = " + read + "; " + write + step +
               "); return cp3_old " + op + " " + amount + "; }())";
    }
    return head + "const auto cp3_old = " + read + "; " + write + step +
           "); return cp3_old; }())";
}

std::string Generator::emitConditional(const ConditionalExpr& c) {
    const CppInfo A = info(*c.whenTrue);
    const CppInfo B = info(*c.whenFalse);
    const CppInfo whole = info(c);
    if (whole.shape == Shape::Native) {
        const std::optional<Type> saved = expected_;
        expected_ = whole.type;
        const std::string left = expr(*c.whenTrue);
        const std::string right = expr(*c.whenFalse);
        expected_ = saved;
        return "(" + cond(*c.condition) + " ? " + left + " : " + right + ")";
    }
    std::string a = expr(*c.whenTrue);
    std::string b = expr(*c.whenFalse);
    if (A.representable && B.representable && A.cpp == B.cpp) {
        return "(" + cond(*c.condition) + " ? " + a + " : " + b + ")";
    }
    // Mixed branches: allow nullish folding into an optional result.
    if (A.shape == Shape::Optional && isNullishLiteral(*c.whenFalse)) {
        return "(" + cond(*c.condition) + " ? " + a + " : std::nullopt)";
    }
    if (B.shape == Shape::Optional && isNullishLiteral(*c.whenTrue)) {
        return "(" + cond(*c.condition) + " ? std::nullopt : " + b + ")";
    }
    // `cond ? nativeValue : undefined|null` (D65): the result is the native
    // type's `std::optional`; wrap the value branch and fold the other.
    if (whole.shape == Shape::Optional) {
        if (A.shape == Shape::Native && isNullishLiteral(*c.whenFalse)) {
            return "(" + cond(*c.condition) + " ? std::optional<" + A.cpp +
                   ">(" + a + ") : std::nullopt)";
        }
        if (B.shape == Shape::Native && isNullishLiteral(*c.whenTrue)) {
            return "(" + cond(*c.condition) + " ? std::nullopt : std::optional<" +
                   B.cpp + ">(" + b + "))";
        }
    }
    // Mixed branches: the result is the union of the two branch types, spelled
    // through the value model (detail/expr_mixed.h).
    detail::MixedBranches m;
    m.left = A;
    m.right = B;
    m.whole = whole;
    m.leftText = a;
    m.rightText = b;
    m.conditionText = cond(*c.condition);
    if (const std::string mixed = detail::mixedConditional(m); !mixed.empty()) {
        return mixed;
    }
    reportTypeError(c, "ternary branches have no common C++ type");
    return "0.0";
}
}  // namespace cp3
