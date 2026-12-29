// =============================================================================
// src/codegen/src/emit/template.cpp - template interpolation and `typeof`
// (STYLE.md section 8).
//
// Both lowerings carry an ordering/value-shape rule that is easiest to read on
// its own:
//
//   * a template with two or more holes chains `append` calls so every part
//     evaluates in source order (C++ does not order `+` operands);
//   * `typeof` reports the runtime shape of the value, including the regex
//     reference type and the two nullish option flavors.
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <string>

#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

// ----- template append-chain reserve estimate --------------------------------
// Per-interpolation reserve allowance for the append chain in emitTemplate,
// from the interpolation's static (sema) type. An estimate only: capacity is
// unobservable, under-reserving merely regrows, and the total is capped so a
// template with very many holes cannot force a pathological allocation
// (1 MiB still covers any realistic template; beyond it the chain simply
// regrows geometrically).
//
//   number / native numeric (f64, f32, i64, u64, ...)   32
//       An f64 shortest repr is at most ~25 chars (17 significand digits +
//       sign + point + exponent); i64/u64 need at most 20. 128-bit natives
//       reach 39 digits (40 with a sign) and get their own allowance.
//   boolean ("false")                                    5
//   enum                                                 16
//   null / undefined ("undefined" is the longer)         9
//   string                                               0
//       Length unknown. Reading it would mean evaluating the hole (or a
//       `.size()` on it) ahead of the holes that precede it, reordering
//       side effects, so strings reserve nothing.
//   Nullable / Union: the largest part allowance (a Nullable also floors
//       at 9, its empty printing). Everything else (unknown, arrays,
//       objects, type parameters, ...): 0.
constexpr std::size_t kTemplateReserveCap = 1024 * 1024;
constexpr std::size_t kNumberReserve = 32;
constexpr std::size_t kNative128Reserve = 40;
constexpr std::size_t kBoolReserve = 5;
constexpr std::size_t kEnumReserve = 16;
constexpr std::size_t kNullishReserve = 9;

std::size_t addCappedReserve(std::size_t total, std::size_t add) {
    if (total >= kTemplateReserveCap || add >= kTemplateReserveCap - total) {
        return kTemplateReserveCap;
    }
    return total + add;
}

std::size_t interpolationReserve(const Type& raw) {
    const Type t = raw.isLiteral() ? raw.literalBaseType() : raw;
    switch (t.kind) {
        case TypeKind::F64:
            return kNumberReserve;
        case TypeKind::Native:
            return (t.name == "i128" || t.name == "u128") ? kNative128Reserve
                                                          : kNumberReserve;
        case TypeKind::Boolean:
            return kBoolReserve;
        case TypeKind::String:
            return 0;
        case TypeKind::Undefined:
        case TypeKind::Null:
            return kNullishReserve;
        case TypeKind::Enum:
            return kEnumReserve;
        case TypeKind::Nullable: {
            std::size_t best = kNullishReserve;
            for (const Type& part : t.parts) {
                const std::size_t partReserve = interpolationReserve(part);
                if (partReserve > best) best = partReserve;
            }
            return best;
        }
        case TypeKind::Union: {
            std::size_t best = 0;
            for (const Type& part : t.parts) {
                const std::size_t partReserve = interpolationReserve(part);
                if (partReserve > best) best = partReserve;
            }
            return best;
        }
        default:
            return 0;
    }
}

// The fail-closed assertion scan behind plainStringHole below, mirroring the
// arrow capture scan (emit/control/arrow.cpp): an `as` / non-null assertion
// anywhere in the hole the structural walk reaches disqualifies direct
// append. `visit` reports every reached node to onNode before descending,
// and every composite expression kind except the assertions themselves is
// descended, so the scan stops at the first assertion it meets.
class AsNonNullScan final : public detail::StructuralWalk {
public:
    bool found = false;

protected:
    bool onNode(const Node& n) override {
        if (n.kind == NodeKind::AsExpr || n.kind == NodeKind::NonNullExpr) {
            found = true;
            return true;  // stop the walk: an assertion was found
        }
        return false;
    }
};

}  // namespace

std::string Generator::emitTemplate(const TemplateLiteral& tl) {
    // With no surrounding text the formatter already produces the entire
    // owning result. Keep its normal type checks and single evaluation.
    if (tl.expressions.size() == 1 && tl.expressions.front() &&
        tl.quasis.size() == 2 && tl.quasis.front() && tl.quasis.back() &&
        tl.quasis.front()->cooked.empty() && tl.quasis.back()->cooked.empty()) {
        return tsCall(*tl.expressions.front());
    }
    // With two or more interpolations the parts cannot stay a chain of `+`:
    // C++ leaves an operator's operand order unspecified (`${c()} ${c()} ${c()}`
    // could run right-to-left). A chain of `append` calls is ordered by the
    // language - each call's postfix-expression is sequenced before its
    // argument - so every part evaluates in source order.
    if (tl.expressions.size() >= 2) {
        // With an estimated size above zero, reserve it on the result
        // before appending: capacity is unobservable, and this stops the
        // append chain reallocating geometrically as interpolations land.
        // The estimate is the literal bytes plus a per-interpolation
        // allowance from each hole's static type (interpolationReserve
        // above; strings allow 0), capped at 1 MiB. The seed lambda only
        // runs the reserve and hands the temporary back by reference (the
        // && parameter keeps it alive for the whole append chain, which is
        // in the same full expression); the interpolations stay outside
        // it, so their order, scope and co_await lowering are unchanged.
        //
        // The parts are built (and each hole's allowance taken) in source
        // order; only the final text assembly, which emits no code, is
        // deferred until the seed size is known.
        //
        // A plain-string hole appends directly: cp3_ts(const std::string&)
        // is the identity copy (runtime::toString(string) returns its
        // argument), so routing through it only buys a temporary copy.
        // Direct append requires the hole's C++ type to be exactly
        // std::string - the same proof the rest of codegen relies on for a
        // String-shaped hole - and excludes forms whose emitter can yield
        // a non-string: an assignment (its write helpers return no
        // assigned value), a string index read (which lowers to a numeric
        // byte read off the fallback receiver type), an await outside a
        // coroutine context (a diagnosed numeric stub), an identifier
        // with no binding or linked spelling (the unresolved-import stub),
        // and any `as` / non-null assertion anywhere in the hole the scan
        // reaches (AsNonNullScan above; an assertion's emission forwards
        // its operand's text, so an excluded form under one - an
        // assignment above all - would otherwise slip past the top-node
        // checks: fail closed, as the arrow capture scan does). Every
        // other hole keeps the cp3_ts formatting path, and
        // valueFormattable applies the same divert-to-"undefined" gate
        // tsCall would.
        const auto plainStringHole = [this](const Expr& hole,
                                            const CppInfo& ci) -> bool {
            if (!ci.representable || ci.shape != Shape::String ||
                ci.cpp != "std::string" || !valueFormattable(ci.type)) {
                return false;
            }
            AsNonNullScan scan;
            scan.walk(hole);
            if (scan.found) return false;
            if (hole.kind == NodeKind::AssignmentExpr) return false;
            if (hole.kind == NodeKind::AwaitExpr) {
                // Idempotent: emitAwait repeats the check (its diagnostic
                // dedups by node, its flags are set again harmlessly).
                return awaitContextOk(hole);
            }
            if (hole.kind == NodeKind::Identifier) {
                const auto& id = static_cast<const Identifier&>(hole);
                if (lookup(id.name)) return true;
                const auto linked = linkedNames_.find(id.name);
                return linked != linkedNames_.end() &&
                       !linked->second.cpp.empty();
            }
            if (hole.kind != NodeKind::IndexExpr) return true;
            const auto& index = static_cast<const IndexExpr&>(hole);
            if (!index.object) return false;
            Type receiver = effectiveType(*index.object);
            if (receiver.isLiteral()) receiver = receiver.literalBaseType();
            return !receiver.isString();
        };
        std::vector<std::string> cookeds;
        cookeds.reserve(tl.quasis.size());
        std::vector<std::string> holeTexts;
        holeTexts.reserve(tl.expressions.size());
        std::size_t totalReserve = 0;
        for (std::size_t i = 0; i < tl.quasis.size(); ++i) {
            const std::string cooked =
                tl.quasis[i] ? tl.quasis[i]->cooked : std::string();
            totalReserve = addCappedReserve(totalReserve, cooked.size());
            cookeds.push_back(cooked);
            if (i < tl.expressions.size()) {
                const Expr& hole = *tl.expressions[i];
                const CppInfo ci = info(hole);
                totalReserve = addCappedReserve(
                    totalReserve, interpolationReserve(ci.type));
                if (plainStringHole(hole, ci)) {
                    noteFamilyUse(hole);
                    holeTexts.push_back(expr(hole));
                } else {
                    holeTexts.push_back(tsCall(hole));
                }
            }
        }
        std::string out;
        if (totalReserve > 0) {
            out = "[](std::string&& cp3_tpl) -> std::string& { cp3_tpl.reserve(" +
                  std::to_string(totalReserve) +
                  "); return static_cast<std::string&>(cp3_tpl); }(std::string())";
        }
        for (std::size_t i = 0; i < cookeds.size(); ++i) {
            const std::string literal = cppStringLiteral(cookeds[i]);
            if (out.empty()) {
                // The bare first part must stay a std::string: it is the
                // object the rest of the chain appends to.
                out = "std::string(" + literal + ")";
            } else if (cookeds[i].find('\0') != std::string::npos) {
                // An embedded NUL keeps the std::string spelling (its
                // construction truncates at the NUL, as before).
                out += ".append(std::string(" + literal + "))";
            } else {
                out += ".append(" + literal + ")";
            }
            if (i < holeTexts.size()) {
                out += ".append(" + holeTexts[i] + ")";
            }
        }
        return out.empty() ? "std::string()" : "(" + out + ")";
    }
    std::string out;
    for (std::size_t i = 0; i < tl.quasis.size(); ++i) {
        const std::string cooked = tl.quasis[i] ? tl.quasis[i]->cooked : std::string();
        out += (out.empty() ? "" : " + ");
        out += "std::string(" + cppStringLiteral(cooked) + ")";
        if (i < tl.expressions.size()) {
            out += " + " + tsCall(*tl.expressions[i]);
        }
    }
    if (out.empty()) {
        out = "std::string()";
    }
    return "(" + out + ")";
}

}  // namespace cp3
