// =============================================================================
// src/sema/src/checks/type/native_types.cpp - the native type-system rules
// (spec 03 / v0.3.0).
//
// The shared name table and the C++ spelling live in src/common
// (cp3/native_types.hpp); this unit owns the sema policy:
//   * the removed `r_'`/`c_'`/`ts_'` prefixes always report the v0.3.0
//     migration error (contract §1.3);
//   * the nullish-union rule for a native value type;
//   * native-mode arithmetic: no implicit numeric conversions at all
//     (contract §3.3) - a mixed native/number or native/native operation is
//     CP3411 naming both types and suggesting `parseTo<T>(x)`.
// =============================================================================
#include "detail/analyzer.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/native_types.hpp"

namespace cp3 {

namespace {

// The CP3411 message a native-mode implicit conversion gets (contract §3.3):
// it names both types and points at the one explicit conversion form.
std::string mixedNativeMessage(const Type& l, const Type& r,
                               const char* what) {
    const NativeTypeInfo* a = nativeById(l.name);
    const NativeTypeInfo* b = nativeById(r.name);
    std::string out = std::string("type mismatch: ") + what;
    if (a != nullptr && b != nullptr && a->cls == NativeClass::Integer &&
        b->cls == NativeClass::Integer && a->isSigned != b->isSigned) {
        // signed/unsigned mixing: name the signedness (mixed-signedness test
        // pins "cannot mix signed").
        const Type& signedT = a->isSigned ? l : r;
        const Type& unsignedT = a->isSigned ? r : l;
        out += " signed '" + pretty(signedT) + "' with unsigned '" +
               pretty(unsignedT) + "'";
    } else {
        out += " on '" + pretty(l) + "' and '" + pretty(r) + "'";
    }
    out += ": native mode has no implicit numeric conversions; convert "
           "explicitly with parseTo<T>(x)";
    return out;
}

const std::vector<std::string>& mixedNativeHints() {
    static const std::vector<std::string> kHints = {
        "convert one operand explicitly with parseTo<T>(x), e.g. "
        "parseTo(x, i32) or parseTo(x, f64)"};
    return kHints;
}

}  // namespace

Type Analyzer::resolvePrefixedType(PrefixedType& pt) {
    // v0.3.0 contract §1.3: the type-name prefixes are removed. The node is
    // still built by the parser so the diagnostic can quote the exact
    // spelling; resolution always fails with the migration text.
    report(diagcode::kUnknownType, pt.span,
           resolveNativeTypeName(pt.prefix, pt.name).error);
    return Type::unknown();
}

void Analyzer::rejectNativeUnion(const Type& result, const SourceSpan& span) {
    // Codegen lowers a nullish option over one native value type
    // (`u32 | undefined` -> std::optional, `T?` -> Maybe). A non-nullish
    // variant over the scalar types supported by native bindings also has a
    // stable C++ representation.
    if (!result.isUnion()) return;
    if (std::all_of(result.parts.begin(), result.parts.end(), isNativeTaggedUnionMember)) {
        for (const auto& [alias, module] : nativeAliases_) {
            const auto taggedResult = [&](const NativeFunction& function) {
                const auto& fields = function.returnType.parts;
                return !function.unionOutput.empty() &&
                       std::is_permutation(result.parts.begin(), result.parts.end(),
                                           fields.begin(), fields.end());
            };
            if (std::any_of(module->functions.begin(), module->functions.end(), taggedResult)) return;
        }
    }
    std::size_t nonNullish = 0;
    bool hasNative = false;
    for (const Type& part : result.parts) {
        if (part.isNullish()) continue;
        ++nonNullish;
        if (isNativeType(part)) hasNative = true;
    }
    if (hasNative && nonNullish >= 2) {
        report(diagcode::kTypeMismatch, span,
               "type mismatch: a native value type cannot share a "
               "non-nullish union; convert to a common type first");
    }
}

std::optional<Type> Analyzer::evalNativeBinary(BinaryOp op, const Type& ln,
                                               const Type& rn,
                                               const SourceSpan& span) {
    if (!isNativeType(ln) && !isNativeType(rn)) return std::nullopt;
    const Type& native = isNativeType(ln) ? ln : rn;
    if (op == BinaryOp::Power) {
        report(diagcode::kInvalidOperandTypes, span,
               "the native type '" + pretty(native) +
                   "' has no '**' operator; convert it to f64 first");
        return Type::error();
    }
    if (op == BinaryOp::UnsignedShiftRight) {
        report(diagcode::kInvalidOperandTypes, span,
               "the native type '" + pretty(native) +
                   "' has no '>>>' operator; use '>>' or an f64 value");
        return Type::error();
    }
    // Comparisons and equality consume numeric operands and produce boolean;
    // only arithmetic/bitwise/shift feed the native result rule. A comparison
    // still refuses a mixed pair (contract §3.3 applies to every operator).
    const bool comparisonOp =
        op == BinaryOp::LessThan || op == BinaryOp::GreaterThan ||
        op == BinaryOp::LessThanEqual || op == BinaryOp::GreaterThanEqual ||
        op == BinaryOp::Equal || op == BinaryOp::NotEqual ||
        op == BinaryOp::StrictEqual || op == BinaryOp::StrictNotEqual ||
        op == BinaryOp::In;
    // v0.3.0 §3.3: no implicit numeric conversion anywhere. Two operands of
    // the same native type are fine; anything else is CP3411.
    if (isNativeType(ln) && isNativeType(rn)) {
        if (ln.name == rn.name) {
            if (comparisonOp) return std::nullopt;
            return ln;
        }
        reportSuggestive(diagcode::kMixedTypeArithmetic, span,
                         mixedNativeMessage(ln, rn, "cannot mix"),
                         mixedNativeHints());
        return Type::error();
    }
    // Exactly one native operand: the other is `number` (f64) or a number
    // literal that did not adopt the native type.
    reportSuggestive(diagcode::kMixedTypeArithmetic, span,
                     mixedNativeMessage(ln, rn, "cannot mix"),
                     mixedNativeHints());
    return Type::error();
}

}  // namespace cp3
