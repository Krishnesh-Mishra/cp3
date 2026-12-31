// =============================================================================
// src/codegen/src/emit/parallel.cpp - `parallel.for` / `parallel.reduce` /
// `parallel.run` lowering (docs/language-spec/13-concurrency).
//
// The imported parallel receiver submits the kernel asynchronously.
// syncParallel lowers directly to the same kernel in
// cp3/parallel/parallel.hpp:
//
//   parallel.for(range, body)       -> ::cp3::runtime::parallelFor(begin, end, body)
//   parallel.reduce(range, init, b) -> ::cp3::runtime::parallelReduce(begin, end,
//                                      init, b[, combine])
//   parallel.run(f1, ..., fN)       -> ::cp3::runtime::parallelRun(f1, ..., fN)
//
// The range bounds lower to `static_cast<std::int64_t>(expr)`; the closures
// lower through `emitParallelClosure`, which declares the closure's parameters
// with the cp3 types the callee hands them (a `number` index on TypeScript,
// a native i64 index otherwise; the accumulator's type for a reduce) before
// lowering the arrow itself. A reduce body that is one
// of the associative shapes (`acc + <expr>` from 0 where the expression never
// reads the accumulator, `acc * <expr>` from 1, the max/min conditional, or
// `acc + <expr>` over a native integer accumulator) gets a chunked lowering
// with a synthesized combine op, but only when support/parallel_combine.cpp
// proves the expression pure and integer exact; every other reduce keeps the
// sequential 4-argument form, which is still exact. The native-integer form
// calls `parallelReduceIntegerAdd` with an index-only closure: the runtime
// folds checked adds per chunk and proves the sequential prefix, rerunning the
// sequential loop whenever that proof (or any exception) says otherwise.
//
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/class/structural_walk.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/mangle.h"
#include "detail/parallel/parallel.h"
#include "detail/parallel/parallel_combine.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

// A lambda's default capture ignores namespace-scope variables. Worker and
// scaled modules store these variables in thread_local storage, so reading
// them by qualified name on a scheduler thread reads an unrelated instance.
// Resolve each reference on the submitting loop and capture that binding.
class LoopReferences final : public StructuralWalk {
public:
    std::set<std::string> names;

private:
    void readIdentifier(const Identifier& id) override { names.insert(id.name); }
    bool onNode(const Node& node) override {
        if (node.kind == NodeKind::AsExpr) {
            const auto& cast = static_cast<const AsExpr&>(node);
            if (cast.expression) walk(*cast.expression);
        } else if (node.kind == NodeKind::NonNullExpr) {
            const auto& assertion = static_cast<const NonNullExpr&>(node);
            if (assertion.expression) walk(*assertion.expression);
        }
        return false;
    }
};

// A printable label for a diagnostic message: the nominal label when the type
// carries one (class, enum, type parameter), the kind name otherwise.
std::string parallelTypeLabel(const Type& t) {
    return t.name.empty() ? typeKindName(t.kind) : t.name;
}

// The accumulator of a `parallel.reduce` is copied once per element, so it
// must be an ordinary cp3 value type - the same set the worker channel
// carries (D80): a number, string, boolean, array, record, enum, or a
// union/option of those. A live handle, a promise or a function has no
// per-element copy, so it is not an accumulator.
bool isAccumulatorShape(Shape s) {
    switch (s) {
        case Shape::Number:
        case Shape::String:
        case Shape::Bool:
        case Shape::Native:
        case Shape::Array:
        case Shape::Object:
        case Shape::Enum:
        case Shape::Union:
        case Shape::Optional:
        case Shape::Maybe:
            return true;
        default:
            return false;
    }
}

// Why a `parallel.*` closure cannot be lowered. The runtime hands the closure
// plain numbers (the loop index, and the accumulator for a reduce), so the
// closure has to be a plain synchronous function of exactly those parameters:
// an async closure has no event loop to drive its awaits (D71), and the
// runtime calls the closure with a fixed argument list.
struct ClosureFault {
    bool faulty = false;
    const char* code = diagcode::kTypeMismatch;
    std::string message;
};

// The fault of a closure that does not fit the entry point's shape, or a
// non-faulty value when it does. `count` is the number of parameters the
// runtime hands the closure; `params` names them for the diagnostic.
ClosureFault closureFault(const ArrowFunction& a, std::size_t count,
                           const std::string& entry, const std::string& params) {
    ClosureFault fault;
    if (a.isAsync) {
        fault.faulty = true;
        fault.message =
            "type mismatch: " + entry +
            "'s closure cannot be async: pool threads have no event "
            "loop to drive an await";
        return fault;
    }
    if (!a.typeParams.empty()) {
        fault.faulty = true;
        fault.message = "type mismatch: " + entry +
                        "'s closure cannot have type parameters";
        return fault;
    }
    if (a.params.size() != count) {
        fault.faulty = true;
        fault.code = diagcode::kArityMismatch;
        fault.message = "arity mismatch: " + entry + "'s closure must take " +
                        std::to_string(count) +
                        (count == 1 ? " parameter (" : " parameters (") + params +
                        "), got " + std::to_string(a.params.size());
        return fault;
    }
    for (const auto& param : a.params) {
        if (!param || !asIdentifier(param->name.get())) {
            fault.faulty = true;
            fault.message = "type mismatch: " + entry +
                            "'s closure parameters must be plain identifiers";
            return fault;
        }
        if (param->isRest) {
            fault.faulty = true;
            fault.message = "type mismatch: " + entry +
                            "'s closure cannot take a rest parameter";
            return fault;
        }
    }
    return fault;
}

}  // namespace

// -----------------------------------------------------------------------------
// The parallel.* call surface
// -----------------------------------------------------------------------------

// Both binding inference and expression lowering use the positional type
// recorded by sema, including the outer promise for asynchronous calls.
std::optional<Type> Generator::parallelCallType(const CallExpr& c) const {
    if (!c.callee || c.callee->kind != NodeKind::MemberExpr) return std::nullopt;
    const auto* root = asIdentifier(static_cast<const MemberExpr&>(*c.callee).object.get());
    if (!root || (root->name != "parallel" && root->name != "syncParallel"))
        return std::nullopt;
    if (const auto* type = sema_.typeOf(c.nodeId)) return *type;
    return std::nullopt;
}

static bool asyncPool(const CallExpr& c) {
    return asIdentifier(static_cast<const MemberExpr&>(*c.callee).object.get())->name == "parallel";
}

// `range` -> the two `std::int64_t` bound expressions; false when the argument
// is not a `start..end` range (the caller reports).
bool Generator::parallelRange(const Expr& range, std::string& begin,
                              std::string& end) {
    if (range.kind != NodeKind::RangeExpr) return false;
    const auto& r = static_cast<const RangeExpr&>(range);
    if (!r.start || !r.end) return false;
    begin = "static_cast<std::int64_t>(" + expr(*r.start) + ")";
    end = "static_cast<std::int64_t>(" + expr(*r.end) + ")";
    return true;
}

std::string Generator::parallelLoopCaptures(const Node& body, bool byValue) {
    if (!workerProgramModule_ && !scaleMode_ && !workerModule_) return {};
    LoopReferences refs;
    refs.walk(body);
    std::string captures;
    for (const auto& name : refs.names) {
        std::string source;
        if (const auto binding = lookup(name)) {
            if (!binding->global) continue;
            declare(name, binding->type);
            source = moduleRef(name);
        } else {
            const auto it = linkedNames_.find(name);
            if (it == linkedNames_.end() || it->second.fn || it->second.cpp.empty() ||
                it->second.type.kind == TypeKind::Function) continue;
            declare(name, it->second.type);
            source = it->second.cpp;
        }
        captures += byValue ? ", " : ", &";
        captures += mapIdent(name) + " = " + source;
    }
    return captures;
}

// The closure argument of a `parallel.*` call: the arrow lowers into a C++
// lambda, with the first `paramTypes.size()` parameters declared in the codegen
// env (their C++ spellings come from `contextParams`, else sema).
std::string Generator::emitParallelClosure(
    const ArrowFunction& a, const std::vector<Type>& paramTypes,
    const std::vector<std::string>& contextParams, bool byValue) {
    pushScope();
    for (std::size_t i = 0; i < a.params.size() && i < paramTypes.size(); ++i) {
        const Parameter* p = a.params[i].get();
        if (p && p->name && p->name->kind == NodeKind::Identifier) {
            declare(static_cast<const Identifier&>(*p->name).name, paramTypes[i]);
        }
    }
    const auto captures = a.body ? parallelLoopCaptures(*a.body, byValue) : std::string{};
    std::string out = emitArrow(a, contextParams, byValue);
    if (!captures.empty() && (out.starts_with("[=") || out.starts_with("[&")))
        out.insert(2, captures);
    popScope();
    return out;
}

// True when the body is a closure `parallel.*` can lower: not async, no type
// parameters, `count` plain identifier parameters.
bool Generator::parallelClosureShape(const ArrowFunction& a,
                                     std::size_t count) const {
    return !closureFault(a, count, "parallel.*", "the index").faulty;
}

// -----------------------------------------------------------------------------
// The induction parameter of a `parallel.*` closure
// -----------------------------------------------------------------------------
// Sema types the induction variable as `SignedIndex`
// (`stdIntegerType(StdIntegerKind::SignedIndex)`): a `number` on
// TypeScript, a native i64 on the native targets. The closure's C++ spelling
// follows the same rule.
namespace {

struct ParallelIndexParam {
    Type type;
    std::string cpp;
};

ParallelIndexParam parallelIndexParam() {
    return {Type::native("i64"), "std::int64_t"};
}

}  // namespace

std::string Generator::emitParallelFor(const CallExpr& c) {
    if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1]) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: parallel.for takes a range and a "
                           "closure (2 arguments), got " +
                               std::to_string(c.arguments.size()));
        return "0.0";
    }
    if (c.arguments[1]->kind != NodeKind::ArrowFunction) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: parallel.for's second argument must "
                           "be a closure: parallel.for(range, (i) => body)");
        return "0.0";
    }
    const auto& body = static_cast<const ArrowFunction&>(*c.arguments[1]);
    const ClosureFault fault =
        closureFault(body, 1, "parallel.for", "the index");
    if (fault.faulty) {
        reportCodegenError(c, fault.code, fault.message);
        return "0.0";
    }
    std::string begin;
    std::string end;
    if (!parallelRange(*c.arguments[0], begin, end)) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: parallel.for's first argument must "
                           "be a range: parallel.for(0..n, (i) => body)");
        return "0.0";
    }
    const ParallelIndexParam index = parallelIndexParam();
    const std::string closure =
        emitParallelClosure(body, {index.type}, {index.cpp}, asyncPool(c));
    return "::cp3::runtime::parallelFor(" + begin + ", " + end + ", " + closure +
           ")";
}

std::string Generator::emitParallelReduce(const CallExpr& c) {
    if (c.arguments.size() != 3 || !c.arguments[0] || !c.arguments[1] ||
        !c.arguments[2]) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: parallel.reduce takes a range, an "
                           "initializer and a closure (3 arguments), got " +
                               std::to_string(c.arguments.size()));
        return "0.0";
    }
    if (c.arguments[2]->kind != NodeKind::ArrowFunction) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: parallel.reduce's third argument "
                           "must be a closure: parallel.reduce(range, init, "
                           "(acc, i) => body)");
        return "0.0";
    }
    const auto& body = static_cast<const ArrowFunction&>(*c.arguments[2]);
    const ClosureFault fault = closureFault(body, 2, "parallel.reduce",
                                            "the accumulator and the index");
    if (fault.faulty) {
        reportCodegenError(c, fault.code, fault.message);
        return "0.0";
    }
    const CppInfo initInfo = info(*c.arguments[1]);
    if (!initInfo.representable || !isAccumulatorShape(initInfo.shape)) {
        // The accumulator is copied once per element, so it must be an
        // ordinary cp3 value type; a handle, a promise or a function is not
        // one. Sema reports the same rule as CP3913; this is the defensive
        // path for a unit lowered without a sema table.
        reportCodegenError(c, diagcode::kParallelAccumulatorType,
                           "a parallel.reduce accumulator must be a cp3 value "
                           "type (a number, string, boolean, array, record, "
                           "enum, or a union of those), not '" +
                               parallelTypeLabel(initInfo.type) + "'");
        return "0.0";
    }
    std::string begin;
    std::string end;
    if (!parallelRange(*c.arguments[0], begin, end)) {
        reportCodegenError(c, diagcode::kTypeMismatch,
                           "type mismatch: parallel.reduce's first argument "
                           "must be a range: parallel.reduce(0..n, init, "
                           "(acc, i) => body)");
        return "0.0";
    }
    const std::string init = expr(*c.arguments[1]);
    const ParallelIndexParam index = parallelIndexParam();
    const auto combine = parallelReduceCombine(body, *c.arguments[1],
                                               functionDecls_, sema_);
    if (combine && combine->integerAdd) {
        // The exact native-integer fold: the gate proved the body is
        // `acc + rhs` with a pure rhs that never reads `acc`, so the closure
        // only needs the index and the runtime applies the checked add. The
        // return spelling is the accumulator's: the gate required the fold to
        // resolve to the same native type.
        if (intOn()) intFail();
        ++nestingDepth_;
        pushScope();
        declare(combine->indexParam, index.type);
        const auto captures = parallelLoopCaptures(*combine->rhs, asyncPool(c));
        // The old 4/5-argument closure emitted the fold as an arrow body with
        // `expected_` set to the arrow's return type. Reproduce that here: a
        // native return type makes integer literals emit as native tokens
        // (`5LL`, not `5.0`), so the addends stay exactly the sequential ones.
        const std::optional<Type> savedExpected = expected_;
        expected_ = arrowReturnCpType(body, std::nullopt);
        const std::string rhs = expr(*combine->rhs);
        expected_ = savedExpected;
        popScope();
        --nestingDepth_;
        const std::string rhsClosure =
            (asyncPool(c) ? "[=" : "[&") + captures + "](" + index.cpp + " " + mapIdent(combine->indexParam) + ") -> " +
            initInfo.cpp + " {\nreturn " + rhs + ";\n}";
        return "::cp3::runtime::parallelReduceIntegerAdd(" + begin + ", " +
               end + ", " + init + ", " + rhsClosure + ")";
    }
    const std::string closure = emitParallelClosure(
        body, {initInfo.type, index.type}, {initInfo.cpp, index.cpp}, asyncPool(c));
    std::string out = "::cp3::runtime::parallelReduce";
    if (combine) {
        out += std::string("<::cp3::runtime::ParallelCombineKind::") +
               combine->kind + ">";
        out += "(" + begin + ", " + end + ", " + init + ", " + closure + ", " +
               combine->lambda + ")";
        return out;
    }
    return out + "(" + begin + ", " + end + ", " + init + ", " + closure +
           ")";
}

std::string Generator::emitParallelRun(const CallExpr& c) {
    if (c.arguments.empty()) {
        reportCodegenError(c, diagcode::kArityMismatch,
                           "arity mismatch: parallel.run takes at least one "
                           "callable, got 0");
        return "0.0";
    }
    std::vector<std::string> closures;
    closures.reserve(c.arguments.size());
    for (const auto& arg : c.arguments) {
        if (!arg || arg->kind != NodeKind::ArrowFunction) {
            reportCodegenError(c, diagcode::kTypeMismatch,
                               "type mismatch: parallel.run's arguments must be "
                               "closures: parallel.run(f1, ..., fN)");
            return "0.0";
        }
        const auto& body = static_cast<const ArrowFunction&>(*arg);
        if (!parallelClosureShape(body, 0)) {
            // The shapes sema rejects as CP3912 (checks/parallel_check.cpp):
            // mirror the same program errors so a codegen-only pass reports
            // them instead of skipping the unit.
            if (body.isAsync) {
                reportCodegenError(
                    c, diagcode::kParallelClosureShape,
                    "a parallel.* closure cannot be async: pool threads have no event loop, so an "
                    "await inside the closure would never be driven");
            } else if (!body.typeParams.empty()) {
                reportCodegenError(
                    c, diagcode::kParallelClosureShape,
                    "a parallel.run() closure cannot be generic: the call site "
                    "has no argument to infer its type parameters from");
            } else {
                reportCodegenError(
                    c, diagcode::kParallelClosureShape,
                    "a parallel.run() closure takes no parameters: the call "
                    "runs each closure with no arguments");
            }
            return "0.0";
        }
        closures.push_back(emitParallelClosure(body, {}, {}, asyncPool(c)));
    }
    return "::cp3::runtime::parallelRun(" + joinStrings(closures, ", ") + ")";
}

std::string Generator::emitParallelCall(const CallExpr& c, const MemberExpr& m) {
    needsParallel_ = true;
    if (intOn()) intFail();
    const bool async = asyncPool(c);
    if (async) needsEventLoop_ = true;
    if ((m.property == "isIdle" || m.property == "whenIdle") && c.arguments.size() == 1) {
        return std::string("::cp3::runtime::") +
               (m.property == "isIdle" ? "parallelIsIdle(" : "parallelWhenIdle(") +
               expr(*c.arguments[0]) + ")";
    }
    std::string call;
    if (m.property == "for") call = emitParallelFor(c);
    else if (m.property == "reduce") call = emitParallelReduce(c);
    else if (m.property == "run") call = emitParallelRun(c);
    else if (m.property == "map" && c.arguments.size() == 2 &&
             c.arguments[1]->kind == NodeKind::ArrowFunction) {
        const auto& arrow = static_cast<const ArrowFunction&>(*c.arguments[1]);
        const Type array = effectiveType(*c.arguments[0]);
        if (array.parts.empty()) return "0.0";
        const auto index = parallelIndexParam();
        std::vector<Type> types{array.parts[0]};
        std::vector<std::string> params{classify(types[0]).cpp};
        if (arrow.params.size() == 2) {
            types.push_back(index.type);
            params.push_back(index.cpp);
        }
        call = "::cp3::runtime::parallelMap(" + expr(*c.arguments[0]) + ", " +
               emitParallelClosure(arrow, types, params, async) + ")";
    } else {
        reportCodegenError(c, diagcode::kMemberNotFound,
                           "'parallel' has no member '" + m.property + "'");
        return "0.0";
    }
    if (call == "0.0") return call;

    // Evaluate ranges, inputs, initializers and owning closures here, before
    // enqueueing. The scheduler receives only completed argument values.
    std::vector<std::string> borrows;
    if (auto it = sema_.parallelCaptures.find(c.nodeId); it != sema_.parallelCaptures.end()) {
        for (const auto& [name, write] : it->second) {
            Identifier id(c.span, name);
            const auto value = emitIdentifier(id);
            if (async)
                borrows.push_back("::cp3::runtime::parallelBorrow(" + value +
                                  (write ? ", true)" : ", false)"));
            else
                borrows.push_back("{(" + value + ").get()" + (write ? ", true}" : ", false}"));
        }
    }
    if (!async) {
        if (borrows.empty()) return call;
        return "(::cp3::runtime::parallelValidate({" + joinStrings(borrows, ", ") +
               "}), " + call + ")";
    }
    const auto open = call.find('(');
    return "::cp3::runtime::parallelSubmit({" + joinStrings(borrows, ", ") +
           "}, [](auto&&... parts) { return " + call.substr(0, open) +
           "(std::forward<decltype(parts)>(parts)...); }, " + call.substr(open + 1);
}

}  // namespace cp3
