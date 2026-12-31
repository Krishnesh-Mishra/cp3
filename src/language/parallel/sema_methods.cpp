// src/language/parallel/sema_methods.cpp - the typed call forms of `parallel.*`
// (docs/language-spec 13, M2-PLAN item 12).
//
// `parallel.for` / `parallel.reduce` take a closure whose parameter types come
// from the call it drives: the induction variable is `number`, and the
// accumulator matches the initializer's value type (widened). Without the
// hook the closure's arrow is checked against ambient parameters, which makes
// even a trivial `acc.sum` walk a type error, and propagates that ambient
// shape into every fresh object literal the body builds.
// =============================================================================
#include "detail/analyzer.h"
#include "detail/parallel_check.h"

#include <cstddef>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "cp3/host/std_integer.hpp"

namespace cp3 {

namespace {

// The inferred signature of a closure passed to `parallel.*`: the parameter
// types the body was checked against. It is published like `inferArrow`'s so
// codegen lowers the closure with matching types.
FuncSig arrowSigOf(const ArrowFunction& arrow, const std::vector<Type>& ctx,
                   const Type& ret) {
    FuncSig as;
    as.ret = ret;
    as.declNodeId = arrow.nodeId;
    for (std::size_t i = 0; i < arrow.params.size(); ++i) {
        const Parameter* p = arrow.params[i].get();
        as.params.push_back(i < ctx.size() ? ctx[i] : Type::unknown());
        as.optional.push_back(p != nullptr &&
                              (p->optional || p->defaultValue != nullptr));
    }
    return as;
}

}  // namespace

// The typed call forms: `parallel.for(range, (i) => body)` binds `i` to the
// typesystem's index width (`usize` in a Rust project, `size_t` in a C++ one,
// `number` in a TypeScript one), and `parallel.reduce(range, init,
// (acc, i) => body)` binds `acc` to the initializer's value type (widened)
// with the same induction width. Returns true for any member call this hook
// typed; false when it is not a known `parallel.*` shape.
bool Analyzer::tryInferParallelMemberCall(CallExpr& call, MemberExpr& m,
                                          Type& out) {
    if (!parallel_detail::isParallelRoot(m.object.get())) return false;
    const std::string& prop = m.property;
    const bool async = static_cast<Identifier&>(*m.object).name == "parallel";
    const auto finish = [&](Type value) {
        out = withType(call, async ? promiseOf(value) : value);
        return true;
    };
    if (prop == "isIdle" || prop == "whenIdle") {
        if (call.arguments.size() == 1 && call.arguments.front()) {
            const auto type = inferExpr(*call.arguments.front());
            if (type.kind != TypeKind::Array && !type.isError() && !type.isUnknown())
                report(diagcode::kTypeMismatch, call.span, "parallel." + prop +
                    " expects an array. Await the task before changing a captured scalar.");
        } else inferArgs(call);
        out = withType(call, prop == "isIdle" ? Type::boolean() : promiseOf(Type::voidType()));
        return true;
    }
    if (prop == "map") {
        if (call.arguments.size() != 2 || !call.arguments[0] || !call.arguments[1] ||
            call.arguments[1]->kind != NodeKind::ArrowFunction) {
            inferArgs(call);
            out = withType(call, Type::unknown());
            return true;
        }
        const Type input = inferExpr(*call.arguments[0]);
        if (input.kind != TypeKind::Array || input.parts.empty() ||
            call.arguments[0]->kind == NodeKind::RangeExpr) {
            report(diagcode::kTypeMismatch, call.span,
                   "parallel.map expects an array and a function (value, index) => result");
            out = withType(call, Type::unknown());
            return true;
        }
        auto& arrow = static_cast<ArrowFunction&>(*call.arguments[1]);
        std::vector<Type> params{input.parts[0]};
        if (arrow.params.size() == 2)
            params.push_back(stdIntegerType(StdIntegerKind::SignedIndex));
        Type ret = widen(inferArrowReturn(arrow, params));
        if (ret.isVoid() || ret == Type::undefined() || isPromiseType(ret))
            report(diagcode::kTypeMismatch, arrow.span, "parallel.map must return a synchronous value for every element");
        FuncSig sig = arrowSigOf(arrow, params, ret);
        publishFunction(sig, "");
        arrowSigs_[arrow.nodeId] = std::move(sig);
        return finish(Type::array(ret));
    }
    if (prop == "for" || prop == "reduce") {
        const std::size_t minArgs = prop == "for" ? 2 : 3;
        if (call.arguments.size() != minArgs || !call.arguments[1]) {
            inferArgs(call);
            out = withType(call, Type::unknown());
            return true;
        }
        Expr* bodyExpr = call.arguments.back().get();
        if (!bodyExpr || bodyExpr->kind != NodeKind::ArrowFunction) {
            inferArgs(call);
            out = withType(call, Type::unknown());
            return true;
        }
        auto& arrow = static_cast<ArrowFunction&>(*bodyExpr);
        // The runtime hand the closure a `std::int64_t` induction variable,
        // so the signed index kind is the exact match (Rust `isize`,
        // C++ `ptrdiff_t`, cp3 `number` in a TypeScript project).
        const Type indexType =
            stdIntegerType(StdIntegerKind::SignedIndex);
        std::vector<Type> ctx;
        Type acc = indexType;
        if (prop == "reduce") {
            acc = widen(inferExpr(*call.arguments[1]));
            if (acc.kind == TypeKind::Class || isPromiseType(acc) || acc.kind == TypeKind::Function) {
                report(diagcode::kParallelAccumulatorType, call.span,
                       "a parallel.reduce accumulator must be a cp3 value type. Use a record or scalar as the initial value.");
            }
            ctx = {acc, indexType};
        } else {
            ctx = {indexType};
        }
        Type ret = widen(inferArrowReturn(arrow, ctx));
        if (arrow.nodeId != 0) {
            FuncSig as = arrowSigOf(arrow, ctx, ret);
            publishFunction(as, "");
            arrowSigs_[arrow.nodeId] = std::move(as);
        }
        return finish(prop == "for" ? Type::voidType() : acc);
    }
    if (prop == "run") {
        std::vector<Type> results;
        for (auto& arg : call.arguments) {
            if (!arg) continue;
            inferExpr(*arg);
            const auto found = arrowSigs_.find(arg->nodeId);
            if (found == arrowSigs_.end()) continue;
            Type value = widen(found->second.ret);
            if (isPromiseType(value) && !found->second.isAsync)
                report(diagcode::kTypeMismatch, arg->span,
                       "parallel.run requires a completed value. Await promises before dispatch.");
            results.push_back(std::move(value));
        }
        return finish(makeObjectType({}, false, true, std::move(results)));
    }
    return false;
}

}  // namespace cp3
