// =============================================================================
// src/codegen/src/support/int_mode.cpp - the int64 fast path for `number` (D64).
//
// cp3 `number` is a double, so an integral hot loop pays for double-domain
// semantics (`%` is a libm call, and the divisions the hardware cannot do in
// integer registers). This unit lowers a whole function to a guarded
// std::int64_t body when that is provably observationally identical:
//
//   * `intEligible` accepts a non-async function returning `number` whose
//     parameters are all plain `number` values (no rest/ref/optional/default).
//   * `intBody` emits the body once with `intMode_` set: every node whose type
//     is `number` lowers to a std::int64_t expression built from the guarded
//     helpers in cp3/core/arith.hpp (`iadd`, `imulConst`, `idiv`, ...). Any node the
//     fast path cannot lower exactly calls `intFail()` instead of emitting
//     something unsound, so the attempt is discarded. Proof equals emission:
//     there is no separate analysis pass that could disagree with the emit.
//   * A discarded attempt leaves the ordinary double body as the only
//     lowering; a kept one is emitted next to it as `cp3_i64_<name>`.
//   * The public function then guards its arguments ONCE (`toInt64Exact`),
//     calls the fast body, and falls through to the ordinary double body when
//     a guard rejects an argument or when a guarded operation bails (a thrown
//     `arith::IntBail`, caught around that one call).
//
// The invariant that makes the two bodies agree is `|v| <= 2^53` for every
// value in the region: each int64 value is then exactly the double of the same
// magnitude, so each operation is exactly the double operation, and every
// operation that would leave the invariant bails instead of returning a value.
// A bail is never observable: the wrapper re-runs the double body from the
// start, and the fast body has no side effects (no call, no throw, no yield,
// so nothing can have been observed before the bail). The full correctness
// argument lives in cp3/core/arith.hpp.
//
// Guard placement: integrality and range of the *arguments* are checked once
// per call by the wrapper (loop-invariant: never re-tested per iteration), and
// the per-operation checks only keep the invariant (a range test on the result
// of an addition, `b != 0` and divisibility for `/` and `%`), which is what
// lets the loop itself run on the int64 ALU.
//
// `%` lowering (item 2 of D64) shares this file: `modCall` is the double-domain
// `a % b`, used by functions that are not int64 regions too.
// =============================================================================
#include "detail/generator/generator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "detail/generator/cpp_writer.h"
#include "detail/int/int_reads.h"
#include "detail/generator/mangle.h"
#include "detail/int/int_div_facts.h"
#include "detail/generator/type_map.h"

namespace cp3 {

using namespace detail;

namespace {

constexpr const char* kArith = "::cp3::runtime::arith::";

// A placeholder for a failed attempt: the text is thrown away with it.
constexpr const char* kNoValue = "std::int64_t(0)";

std::string arith(const char* fn) { return std::string(kArith) + fn; }

}  // namespace

// -----------------------------------------------------------------------------
// State + predicates
// -----------------------------------------------------------------------------

bool Generator::intOn() const { return intMode_ != nullptr && !intMode_->failed; }

void Generator::intFail() {
    if (intMode_) intMode_->failed = true;
}

bool Generator::intLocal(const std::string& name) const {
    const auto binding = lookup(name);
    // The fast body can only hold plain `number` storage; anything else
    // (optional/union/strings/etc.) must bail so the double body does the
    // work - the narrowing pass rewrites the use site for the plain path.
    return binding && !binding->global && !binding->cell &&
           classify(binding->type).shape == Shape::Number;
}

bool Generator::numberTyped(const Expr& e) const {
    return classify(effectiveType(e)).shape == Shape::Number;
}

bool Generator::intBinding(const CppInfo& ci) const {
    return intOn() && ci.shape == Shape::Number;
}

// The C++ type source of a local binding: the declared/inferred type, else the
// initializer's (the same rule the emitter has always used).
CppInfo Generator::bindingCpp(const VariableDeclarator& d) const {
    const std::optional<Type> declared = resolvedBindingType(d);
    CppInfo ci = declared ? classify(*declared) : CppInfo{};
    if (!ci.representable && d.init) {
        const CppInfo fromInit = info(*d.init);
        if (fromInit.representable) ci = fromInit;
    }
    return ci;
}

void Generator::declareBinding(const VariableDeclarator& d) {
    if (!d.id || d.id->kind != NodeKind::Identifier) {
        // A destructuring binding is not modelled in the region: the names it
        // binds would be unknown (or stale) to the fast body.
        if (intOn()) intFail();
        return;
    }
    const std::string& name = static_cast<const Identifier&>(*d.id).name;
    intNewBinding(name);
    const bool cell = isCell(name);
    // A binding the fast path lowers to int64 is a `number` in the region, and
    // it is recorded as one so the type queries agree with the C++ type.
    if (intBinding(bindingCpp(d))) {
        declare(name, Type::number(), cell);
    } else {
        declare(name, resolvedBindingType(d), cell);
    }
}

void Generator::intNewBinding(const std::string& name) {
    // The deferred marks are keyed by name, so a shadowing declaration would
    // make them lie about the inner binding: fail the attempt instead.
    if (intMode_ && intMode_->deferred.count(name)) intFail();
    // A divisibility fact is about the old binding, never the new one. Drop it
    // when the name is rebound (a block shadow or a `var` redeclaration).
    detail::dropDivisibleFacts(intMode_.get(), name);
}

bool Generator::intDeferable(const std::string& name) const {
    // A name with a read outside a `return` is observed in the ordinary
    // double domain, so it must stay inside the invariant. A walk that met an
    // unmodelled construct returns `nullopt`: nothing is deferred then.
    return intMode_ != nullptr && intMode_->readOutsideReturns &&
           intMode_->readOutsideReturns->count(name) == 0;
}

// -----------------------------------------------------------------------------
// `%` lowering (the double-domain operator, D64 item 2)
// -----------------------------------------------------------------------------

std::string Generator::modCall(const std::string& lhs, const Expr& rhs,
                               const std::string& rhsText) {
    needsArith_ = true;
    // A literal or resolved immutable numeric constant compiles to a constant
    // divisor remainder. `modConst` retains the exact double fallback for
    // fractional operands and signed zero, so ordinary number semantics stay
    // intact while integral hot loops avoid a dynamic divisor check.
    std::optional<std::int64_t> divisor = integralLiteralValue(rhs);
    if (!divisor && rhs.kind == NodeKind::Identifier) {
        const auto binding = sema_.resolvedBindings.find(rhs.nodeId);
        if (binding != sema_.resolvedBindings.end()) {
            const auto value = numericConstBindings_.find(binding->second);
            if (value != numericConstBindings_.end() &&
                std::isfinite(value->second) &&
                std::floor(value->second) == value->second &&
                value->second >= -9007199254740991.0 &&
                value->second <= 9007199254740991.0) {
                divisor = static_cast<std::int64_t>(value->second);
            }
        }
    }
    if (divisor && *divisor != 0) {
        return arith("modConst<") + std::to_string(*divisor) + "LL>(" + lhs + ")";
    }
    return arith("mod(") + lhs + ", " + rhsText + ")";
}

// -----------------------------------------------------------------------------
// The int64 emitters (only reached while an attempt is in flight)
// -----------------------------------------------------------------------------

// Every emitter below returns C++ text whose type is std::int64_t and that is
// observationally identical to the double expression it replaces, or calls
// `intFail()` and returns a placeholder (the attempt is discarded either way).

std::string Generator::intLiteral(const Expr& e) {
    if (auto v = integralLiteralValue(e)) {
        return "std::int64_t(" + std::to_string(*v) + ")";
    }
    // A fractional or out-of-range literal has no exact int64 value.
    intFail();
    return kNoValue;
}

std::string Generator::intIdentifier(const Identifier& id) {
    // A name with no plain frame-local binding is a module global, a shared
    // closure cell, `NaN`, `Infinity` or a hoisted read: all of them are
    // doubles (or cells), never int64.
    if (!intLocal(id.name)) {
        intFail();
        return kNoValue;
    }
    if (intMode_ && intMode_->deferred.erase(id.name) > 0) {
        // The bound check of this value was deferred (see intDeferable): this
        // read is where it becomes observable again, so restore the invariant
        // here. A comma expression keeps the text usable as an operand.
        return "(" + arith("pass(") + mapIdent(id.name) + "), " + mapIdent(id.name) + ")";
    }
    return mapIdent(id.name);
}

std::string Generator::intNumberExpr(const Expr& e) {
    switch (e.kind) {
        case NodeKind::NumberLiteral:
            return intLiteral(e);
        case NodeKind::Identifier:
            return intIdentifier(static_cast<const Identifier&>(e));
        case NodeKind::BinaryExpr:
            return intBinary(static_cast<const BinaryExpr&>(e));
        case NodeKind::UnaryExpr:
            return intUnary(static_cast<const UnaryExpr&>(e));
        case NodeKind::UpdateExpr:
            return intUpdate(static_cast<const UpdateExpr&>(e));
        case NodeKind::AssignmentExpr:
            return intAssignment(static_cast<const AssignmentExpr&>(e));
        case NodeKind::ConditionalExpr:
            return intConditional(static_cast<const ConditionalExpr&>(e));
        case NodeKind::LogicalExpr:
            return intLogical(static_cast<const LogicalExpr&>(e));
        default:
            // Calls, members, indexes, `await`, objects/arrays, `this`: none
            // of them is provably in the region.
            intFail();
            return kNoValue;
    }
}


std::string Generator::intBinary(const BinaryExpr& b) {
    if (!numberTyped(*b.left) || !numberTyped(*b.right)) {
        // `number op non-number`: sema rejects most of these, and the rest (an
        // `unknown` operand) cannot be proven exact. A string `+` never gets
        // here: the dispatcher routes by the node's own type, which is then
        // `string`.
        intFail();
        return kNoValue;
    }
    const std::string lhs = expr(*b.left);
    const std::string rhs = expr(*b.right);
    switch (b.op) {
        case BinaryOp::Add:
            return arith("iadd(") + lhs + ", " + rhs + ")";
        case BinaryOp::Subtract:
            return arith("isub(") + lhs + ", " + rhs + ")";
        case BinaryOp::Multiply:
            return intProduct(b);
        case BinaryOp::Divide:
            // A guard `name % k == 0` in force proves the idiv remainder check
            // dead; k > 0 and name in range make the quotient exact. A power of
            // two is an arithmetic right shift: C++20 rounds signed `>>` toward
            // negative infinity, which is exact here.
            if (const auto k = detail::divisibleModulus(b, intMode_.get())) {
                if ((*k & (*k - 1)) == 0 && *k <= (std::int64_t{1} << 62)) {
                    int shift = 0;
                    for (std::int64_t v = *k; v > 1; v >>= 1) ++shift;
                    return "(" + lhs + " >> " + std::to_string(shift) + ")";
                }
                return "(" + lhs + " / " + rhs + ")";
            }
            return arith("idiv(") + lhs + ", " + rhs + ")";
        case BinaryOp::Modulo:
            return arith("imod(") + lhs + ", " + rhs + ")";
        default:
            intFail();
            return kNoValue;
    }
}

// `a * b`: a compile-time factor turns the guard into a constant comparison
// (`imulConst<K>`) and the product into a shift/lea.
std::string Generator::intUnary(const UnaryExpr& u) {
    if (!u.operand || !numberTyped(*u.operand)) {
        intFail();
        return kNoValue;
    }
    const std::string v = expr(*u.operand);
    switch (u.op) {
        case UnaryOp::Negate:
            // `ineg(0)` bails: the double result would be a negative zero.
            return arith("ineg(") + v + ")";
        case UnaryOp::Plus:
            return v;
        default:
            intFail();
            return kNoValue;
    }
}

std::string Generator::intAssignment(const AssignmentExpr& a) {
    if (!a.target || a.target->kind != NodeKind::Identifier || !a.value ||
        !numberTyped(*a.target) || !numberTyped(*a.value)) {
        intFail();
        return kNoValue;
    }
    const auto& id = static_cast<const Identifier&>(*a.target);
    // A local binding only: a module global or shared cell stays a double, so
    // assigning int64 text to it would not compile, and a write to shared state
    // before a bail would be repeated by the double body.
    if (!intLocal(id.name)) {
        intFail();
        return kNoValue;
    }
    return intAssignText(a, id);
}

// The value of a deferred assignment: a `+`/`-` with a small integral literal,
// the one shape whose unchecked result cannot overflow int64 in any runnable
// time. Each raw store moves the value by at most 512 (a raw operand is either
// a deferred value, whose magnitude is inherited, or an in-range expression),
// so an overflow needs on the order of 2^54 raw stores. Returns an empty string
// for every other shape, and the caller then uses the checked lowering.
std::string Generator::intAssignText(const AssignmentExpr& a, const Identifier& id) {
    const std::string bare = mapIdent(id.name);
    if (a.op == AssignOp::Assign) {
        // Only a statement's own expression may defer: its value is discarded,
        // so the raw result is never observed. The operands are emitted with
        // the flag cleared, so a nested assignment stays checked (its value
        // would flow into this one).
        const bool mayDefer = intMode_ && intMode_->stmtExpr && intDeferable(id.name);
        intMode_->stmtExpr = false;
        const std::string raw = mayDefer ? intAssignValue(*a.value) : std::string();
        if (!raw.empty()) {
            detail::dropDivisibleFacts(intMode_.get(), id.name);
            intMode_->deferred.insert(id.name);
            return "(" + bare + " = " + raw + ")";
        }
        intMode_->deferred.erase(id.name);
        const std::string value = expr(*a.value);
        detail::dropDivisibleFacts(intMode_.get(), id.name);
        return "(" + bare + " = " + value + ")";
    }
    intMode_->stmtExpr = false;
    // A read-modify-write needs the old value in range before the operation.
    const std::string value = expr(*a.value);
    const std::string read = expr(*a.target);
    intMode_->deferred.erase(id.name);
    detail::dropDivisibleFacts(intMode_.get(), id.name);
    switch (a.op) {
        case AssignOp::Add:
            return "(" + bare + " = " + arith("iadd(") + read + ", " + value + "))";
        case AssignOp::Subtract:
            return "(" + bare + " = " + arith("isub(") + read + ", " + value + "))";
        case AssignOp::Multiply:
            return "(" + bare + " = " + arith("imul(") + read + ", " + value + "))";
        case AssignOp::Divide:
            return "(" + bare + " = " + arith("idiv(") + read + ", " + value + "))";
        case AssignOp::Modulo:
            return "(" + bare + " = " + arith("imod(") + read + ", " + value + "))";
        default:
            intFail();
            return kNoValue;
    }
}

std::string Generator::intConditional(const ConditionalExpr& c) {
    if (!c.whenTrue || !c.whenFalse || !numberTyped(*c.whenTrue) ||
        !numberTyped(*c.whenFalse)) {
        intFail();
        return kNoValue;
    }
    const std::string test = c.condition ? cond(*c.condition) : "false";
    return "(" + test + " ? " + expr(*c.whenTrue) + " : " + expr(*c.whenFalse) + ")";
}

std::string Generator::intLogical(const LogicalExpr& l) {
    if (!l.left || !l.right || !numberTyped(*l.left) || !numberTyped(*l.right)) {
        intFail();
        return kNoValue;
    }
    // The ordinary lowering keeps whatever C++ type its operands have, so with
    // both operands in the region it stays int64 end to end (`cp3_truthy` and
    // `cp3_ts` have int64 overloads in the generated helper block).
    return emitLogical(l);
}

// -----------------------------------------------------------------------------
// The function-level orchestration (driven by addFunction)
// -----------------------------------------------------------------------------

bool Generator::intEligible(const FunctionDeclaration& fd, const std::string& ret) const {
    if (fd.isAsync || !fd.body || ret != "double") return false;
    // The fast path models no arrow, destructuring pattern, for-of loop or
    // object literal, so a body containing any of them bails out here.
    if (detail::bodyHasClosureOrPattern(*fd.body)) return false;
    // A captured-and-reassigned local of this frame lowers to the shared
    // `Cell<T>` representation, which the fast path does not model either.
    const auto cells = captures_.frameCells.find(fd.nodeId);
    if (cells != captures_.frameCells.end() && !cells->second.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < fd.params.size(); ++i) {
        if (!fd.params[i]) return false;
        const Parameter& p = *fd.params[i];
        if (p.isRest || p.isRef || p.optional || p.defaultValue) return false;
        if (!p.name || p.name->kind != NodeKind::Identifier) return false;
        const std::optional<Type> pt = parameterType(p, fd, i);
        if (!pt || classify(*pt).shape != Shape::Number) return false;
    }
    return true;
}

// Emits the fast body once, with diagnostics suppressed and every fresh-name
// counter restored: a discarded attempt must leave no trace at all.
std::string Generator::intBody(const FunctionDeclaration& fd, bool& kept) {
    intMode_ = std::make_unique<IntMode>();
    if (fd.body) intMode_->readOutsideReturns = namesReadOutsideReturns(*fd.body);
    suppressDiagnostics_ = true;
    const std::string savedReturn = currentReturn_;
    const int savedCounter = uniqueCounter_;
    currentReturn_ = "std::int64_t";
    ++nestingDepth_;
    std::string body;
    pushScope();
    for (std::size_t i = 0; i < fd.params.size(); ++i) {
        const Parameter& p = *fd.params[i];
        if (p.name && p.name->kind == NodeKind::Identifier) {
            declare(static_cast<const Identifier&>(*p.name).name, parameterType(p, fd, i));
        }
    }
    if (fd.body) stmt(*fd.body, body, 1);
    popScope();
    --nestingDepth_;
    currentReturn_ = savedReturn;
    uniqueCounter_ = savedCounter;
    suppressDiagnostics_ = false;
    kept = intOn();
    if (kept) needsArith_ = true;
    intMode_.reset();
    return body;
}

std::string Generator::intSignature(const FunctionDeclaration& fd) const {
    std::vector<std::string> params;
    for (const auto& p : fd.params) {
        const auto& id = static_cast<const Identifier&>(*p->name);
        params.push_back("std::int64_t " + mapIdent(id.name));
    }
    return "CP3_NOINLINE std::int64_t cp3_i64_" + mapIdent(fd.name) + "(" +
           joinStrings(params, ", ") + ")";
}

// The wrapper prologue: one integrality/range guard per argument, then the
// fast call inside a try/catch. The guard runs once per call, never inside the
// loop the fast body may contain; a `catch` means the fast body bailed, and
// control falls through to the ordinary double body that follows.
std::string Generator::intWrapperPrologue(const FunctionDeclaration& fd) const {
    const std::string callee = "cp3_i64_" + mapIdent(fd.name);
    std::vector<std::string> guards;
    std::vector<std::string> args;
    std::string locals;
    for (std::size_t i = 0; i < fd.params.size(); ++i) {
        const auto& id = static_cast<const Identifier&>(*fd.params[i]->name);
        const std::string local = "cp3_i64_arg" + std::to_string(i);
        line(locals, 2, "std::int64_t " + local + " = 0;");
        guards.push_back(arith("toInt64Exact(") + mapIdent(id.name) + ", " + local + ")");
        args.push_back(local);
    }
    const std::string call = callee + "(" + joinStrings(args, ", ") + ")";
    std::string out;
    line(out, 1, "{");
    out += locals;
    int indent = 2;
    if (!guards.empty()) {
        line(out, indent, "if (" + joinStrings(guards, " && ") + ") {");
        ++indent;
    }
    line(out, indent, "try {");
    line(out, indent + 1, "return static_cast<double>(" + call + ");");
    line(out, indent, "} catch (const " + arith("IntBail&) {"));
    line(out, indent, "}");
    if (!guards.empty()) line(out, indent - 1, "}");
    line(out, 1, "}");
    return out;
}

// -----------------------------------------------------------------------------
// Loop-local int64 promotion analysis (worker-transfer fix 4)
// -----------------------------------------------------------------------------
//
// The whole-function fast path above bails on any call, string or array in
// the body, so a hot counted loop inside an otherwise double function (the
// worker-transfer build/fold loops) never promotes. This analysis proves ONE
// loop at a time, fail-closed:
//
//   * counter: a `for` integral-literal init (or a `while` counter gated at
//     entry by `toInt64Exact`), a plain `counter < bound` / `<=` (or mirror)
//     test, and exactly one unit step (the `for` update, resp. the `while`
//     body's last statement); the counter is a plain `number`, never
//     captured (the whitelisted body holds no closure), and bound /
//     accumulator / invariant identifiers are never written in the body.
//   * body: only whitelisted statements - a string append
//     `s += String.fromCharCode(affine)` (or its `s = s + ...` twin), or an
//     accumulator `acc += <snapshot byte site>` over one shared string
//     receiver - never both. The affine grammar is literals, the counter,
//     bound/invariant identifiers and numeric consts under `+`/`-`,
//     `*`-by-constant, `%`-by-constant, and one root conditional whose test
//     mentions neither the counter nor the accumulator.
//   * ranges: every linear form (each `%` operand and each affine root /
//     conditional branch) becomes a runtime constraint
//     `|a| * counterAbs + Σ|b_k| * |inv_k| + |c| + Σ|mod| <= 2^53`, so the
//     int64 spelling of each intermediate is the exact double result; the
//     accumulator gate additionally bounds `trips * 255 + |acc0| <= 2^53`.
//     A fractional init / bound / invariant fails its `toInt64Exact` gate at
//     runtime and the loop takes the ordinary double emission unchanged.
// -----------------------------------------------------------------------------

namespace {

constexpr std::int64_t kLoopIntLimit = std::int64_t{1} << 53;

std::optional<std::uint32_t> loopBindingOf(const SemaResult& sema,
                                           std::uint32_t nodeId) {
    const auto it = sema.resolvedBindings.find(nodeId);
    if (it == sema.resolvedBindings.end()) return std::nullopt;
    return it->second;
}

Type loopBaseType(Type t) {
    if (t.isLiteral()) t = t.literalBaseType();
    return t;
}

// An integral literal (optionally negated) within ±2^53, rejecting -0.
std::optional<std::int64_t> loopIntegralLiteral(const Expr* e) {
    if (!e) return std::nullopt;
    double value = 0.0;
    if (e->kind == NodeKind::NumberLiteral) {
        value = static_cast<const NumberLiteral&>(*e).value;
    } else if (e->kind == NodeKind::UnaryExpr) {
        const auto& unary = static_cast<const UnaryExpr&>(*e);
        if (unary.op != UnaryOp::Negate || !unary.operand ||
            unary.operand->kind != NodeKind::NumberLiteral) {
            return std::nullopt;
        }
        value = -static_cast<const NumberLiteral&>(*unary.operand).value;
    } else {
        return std::nullopt;
    }
    if (value == 0.0 && std::signbit(value)) return std::nullopt;
    if (!std::isfinite(value) || std::trunc(value) != value ||
        value < -static_cast<double>(kLoopIntLimit) ||
        value > static_cast<double>(kLoopIntLimit)) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value);
}

std::optional<std::int64_t> loopNumericConst(
    const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& consts,
    std::uint32_t nodeId) {
    const auto binding = loopBindingOf(sema, nodeId);
    if (!binding) return std::nullopt;
    const auto value = consts.find(*binding);
    if (value == consts.end() || value->second == 0.0 ||
        !std::isfinite(value->second) ||
        std::trunc(value->second) != value->second ||
        value->second < -static_cast<double>(kLoopIntLimit) ||
        value->second > static_cast<double>(kLoopIntLimit)) {
        // A zero const is fine as a value; only the divisor use rejects it.
        if (value != consts.end() && value->second == 0.0) {
            return std::int64_t(0);
        }
        return std::nullopt;
    }
    return static_cast<std::int64_t>(value->second);
}

bool loopFitsLimit(__int128 v) {
    return v >= -static_cast<__int128>(kLoopIntLimit) &&
           v <= static_cast<__int128>(kLoopIntLimit);
}

struct LoopLinForm {
    std::int64_t counterCoeff = 0;
    std::unordered_map<std::uint32_t, std::int64_t> inv;
    std::int64_t constTerm = 0;
    std::int64_t modAbs = 0;
    bool hasTerms() const { return counterCoeff != 0 || !inv.empty(); }
    bool pureConst() const { return !hasTerms() && modAbs == 0; }
    __int128 constAbsTotal() const {
        __int128 total = constTerm >= 0 ? constTerm : -static_cast<__int128>(constTerm);
        return total + modAbs;
    }
};

struct LoopAffineCtx {
    const SemaResult* sema = nullptr;
    const std::unordered_map<std::uint32_t, double>* consts = nullptr;
    std::function<Type(const Expr&)> eff;
    std::uint32_t counterBinding = 0;
    std::uint32_t boundBinding = 0;
    std::string counterName;
    std::string accumulatorName;
    std::string stringTargetName;
    std::unordered_map<std::uint32_t, LoopInt64Plan::Invariant> invariants;
};

std::optional<LoopLinForm> loopScaleForm(const LoopLinForm& form,
                                         std::int64_t k) {
    LoopLinForm out;
    const __int128 counter = static_cast<__int128>(form.counterCoeff) * k;
    const __int128 constant = static_cast<__int128>(form.constTerm) * k;
    const __int128 modAbs = static_cast<__int128>(form.modAbs) *
                            (k >= 0 ? k : -static_cast<__int128>(k));
    if (!loopFitsLimit(counter) || !loopFitsLimit(constant) ||
        !loopFitsLimit(modAbs)) {
        return std::nullopt;
    }
    out.counterCoeff = static_cast<std::int64_t>(counter);
    out.constTerm = static_cast<std::int64_t>(constant);
    out.modAbs = static_cast<std::int64_t>(modAbs);
    for (const auto& [binding, coeff] : form.inv) {
        const __int128 scaled = static_cast<__int128>(coeff) * k;
        if (!loopFitsLimit(scaled)) return std::nullopt;
        if (scaled != 0) {
            out.inv[binding] = static_cast<std::int64_t>(scaled);
        }
    }
    return out;
}

std::optional<LoopLinForm> loopCombineForms(const LoopLinForm& left,
                                            const LoopLinForm& right,
                                            bool subtract) {
    LoopLinForm out = left;
    const auto rightScaled =
        subtract ? loopScaleForm(right, -1) : std::optional<LoopLinForm>(right);
    if (!rightScaled) return std::nullopt;
    const __int128 constant =
        static_cast<__int128>(left.constTerm) + rightScaled->constTerm;
    const __int128 counter =
        static_cast<__int128>(left.counterCoeff) + rightScaled->counterCoeff;
    const __int128 modAbs =
        static_cast<__int128>(left.modAbs) + rightScaled->modAbs;
    if (!loopFitsLimit(constant) || !loopFitsLimit(counter) ||
        !loopFitsLimit(modAbs)) {
        return std::nullopt;
    }
    out.constTerm = static_cast<std::int64_t>(constant);
    out.counterCoeff = static_cast<std::int64_t>(counter);
    out.modAbs = static_cast<std::int64_t>(modAbs);
    for (const auto& [binding, coeff] : rightScaled->inv) {
        const __int128 total =
            static_cast<__int128>(out.inv[binding]) + coeff;
        if (!loopFitsLimit(total)) return std::nullopt;
        if (total == 0) out.inv.erase(binding);
        else out.inv[binding] = static_cast<std::int64_t>(total);
    }
    return out;
}

LoopInt64Plan::AffineConstraint loopFormConstraint(const LoopLinForm& form) {
    LoopInt64Plan::AffineConstraint out;
    out.counterCoeff = form.counterCoeff;
    const __int128 total = form.constAbsTotal();
    out.constAbs = total > kLoopIntLimit
                       ? kLoopIntLimit
                       : static_cast<std::int64_t>(total);
    for (const auto& [binding, coeff] : form.inv) {
        if (coeff != 0) out.invCoeffs.push_back({binding, coeff});
    }
    return out;
}

std::optional<LoopLinForm> loopDecompose(
    const Expr& e, LoopAffineCtx& ctx,
    std::vector<LoopInt64Plan::AffineConstraint>& constraints);

bool loopConditionClean(const Expr* e, const LoopAffineCtx& ctx) {
    if (!e) return false;
    switch (e->kind) {
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(*e);
            const auto binding = loopBindingOf(*ctx.sema, e->nodeId);
            if (binding && *binding == ctx.counterBinding) return false;
            if (!binding && id.name == ctx.counterName) return false;
            if (!ctx.accumulatorName.empty() && id.name == ctx.accumulatorName) {
                return false;
            }
            return true;
        }
        case NodeKind::NumberLiteral:
        case NodeKind::StringLiteral:
        case NodeKind::BoolLiteral:
        case NodeKind::NullLiteral:
        case NodeKind::UndefinedLiteral:
            return true;
        case NodeKind::BinaryExpr: {
            const auto& b = static_cast<const BinaryExpr&>(*e);
            return loopConditionClean(b.left.get(), ctx) &&
                   loopConditionClean(b.right.get(), ctx);
        }
        case NodeKind::LogicalExpr: {
            const auto& l = static_cast<const LogicalExpr&>(*e);
            return loopConditionClean(l.left.get(), ctx) &&
                   loopConditionClean(l.right.get(), ctx);
        }
        case NodeKind::UnaryExpr: {
            const auto& u = static_cast<const UnaryExpr&>(*e);
            return u.op != UnaryOp::Delete &&
                   loopConditionClean(u.operand.get(), ctx);
        }
        case NodeKind::ConditionalExpr: {
            const auto& c = static_cast<const ConditionalExpr&>(*e);
            return loopConditionClean(c.condition.get(), ctx) &&
                   loopConditionClean(c.whenTrue.get(), ctx) &&
                   loopConditionClean(c.whenFalse.get(), ctx);
        }
        case NodeKind::MemberExpr:
        case NodeKind::IndexExpr:
            // Getter-capable reads can mutate the snapshotted bound or
            // invariants between entry-gate evaluation and per-iteration
            // test evaluation (the test re-reads the original doubles).
            return false;
        case NodeKind::CallExpr:
            // A call in the conditional test can mutate a global/cell
            // bound or invariant the entry gate already snapshotted.
            return false;
        case NodeKind::TemplateLiteral: {
            const auto& t = static_cast<const TemplateLiteral&>(*e);
            for (const auto& part : t.expressions) {
                if (!part || !loopConditionClean(part.get(), ctx)) return false;
            }
            return true;
        }
        default:
            return false;
    }
}

std::optional<LoopLinForm> loopDecompose(
    const Expr& e, LoopAffineCtx& ctx,
    std::vector<LoopInt64Plan::AffineConstraint>& constraints) {
    switch (e.kind) {
        case NodeKind::NumberLiteral: {
            const auto v = loopIntegralLiteral(&e);
            if (!v) return std::nullopt;
            LoopLinForm form;
            form.constTerm = *v;
            return form;
        }
        case NodeKind::Identifier: {
            const auto& id = static_cast<const Identifier&>(e);
            const auto binding = loopBindingOf(*ctx.sema, e.nodeId);
            if (binding && *binding == ctx.counterBinding) {
                LoopLinForm form;
                form.counterCoeff = 1;
                return form;
            }
            if (binding && ctx.boundBinding != 0 &&
                *binding == ctx.boundBinding) {
                LoopLinForm form;
                form.inv[*binding] = 1;
                return form;
            }
            if (const auto constant =
                    loopNumericConst(*ctx.sema, *ctx.consts, e.nodeId)) {
                LoopLinForm form;
                form.constTerm = *constant;
                return form;
            }
            if (!binding || id.name == ctx.accumulatorName ||
                id.name == ctx.stringTargetName) {
                return std::nullopt;
            }
            if (loopBaseType(ctx.eff(e)).kind != TypeKind::Number) {
                return std::nullopt;
            }
            if (ctx.invariants.count(*binding) == 0) {
                ctx.invariants[*binding] =
                    LoopInt64Plan::Invariant{id.name, *binding, &id};
            }
            LoopLinForm form;
            form.inv[*binding] = 1;
            return form;
        }
        case NodeKind::UnaryExpr: {
            const auto& unary = static_cast<const UnaryExpr&>(e);
            if (!unary.operand ||
                (unary.op != UnaryOp::Negate && unary.op != UnaryOp::Plus)) {
                return std::nullopt;
            }
            const auto inner = loopDecompose(*unary.operand, ctx, constraints);
            if (!inner) return std::nullopt;
            if (unary.op == UnaryOp::Plus) return inner;
            return loopScaleForm(*inner, -1);
        }
        case NodeKind::BinaryExpr: {
            const auto& binary = static_cast<const BinaryExpr&>(e);
            if (!binary.left || !binary.right) return std::nullopt;
            if (binary.op == BinaryOp::Add ||
                binary.op == BinaryOp::Subtract) {
                const auto left = loopDecompose(*binary.left, ctx, constraints);
                const auto right =
                    loopDecompose(*binary.right, ctx, constraints);
                if (!left || !right) return std::nullopt;
                return loopCombineForms(*left, *right,
                                        binary.op == BinaryOp::Subtract);
            }
            if (binary.op == BinaryOp::Multiply) {
                const auto left = loopDecompose(*binary.left, ctx, constraints);
                const auto right =
                    loopDecompose(*binary.right, ctx, constraints);
                if (!left || !right) return std::nullopt;
                if (left->pureConst()) {
                    return loopScaleForm(*right, left->constTerm);
                }
                if (right->pureConst()) {
                    return loopScaleForm(*left, right->constTerm);
                }
                return std::nullopt;
            }
            if (binary.op == BinaryOp::Modulo) {
                std::optional<std::int64_t> divisor =
                    loopIntegralLiteral(binary.right.get());
                if (!divisor && binary.right->kind == NodeKind::Identifier) {
                    divisor = loopNumericConst(*ctx.sema, *ctx.consts,
                                               binary.right->nodeId);
                }
                if (!divisor || *divisor == 0) return std::nullopt;
                const auto inner = loopDecompose(*binary.left, ctx, constraints);
                if (!inner) return std::nullopt;
                if (inner->hasTerms()) {
                    constraints.push_back(loopFormConstraint(*inner));
                } else if (inner->constAbsTotal() > kLoopIntLimit) {
                    return std::nullopt;
                }
                LoopLinForm form;
                form.modAbs = *divisor >= 0 ? *divisor : -*divisor;
                return form;
            }
            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

bool loopDecomposeArg(
    const Expr& arg, LoopAffineCtx& ctx,
    std::vector<LoopInt64Plan::AffineConstraint>& constraints) {
    if (arg.kind == NodeKind::ConditionalExpr) {
        const auto& cond = static_cast<const ConditionalExpr&>(arg);
        if (!cond.condition || !cond.whenTrue || !cond.whenFalse ||
            !loopConditionClean(cond.condition.get(), ctx)) {
            return false;
        }
        for (const Expr* branch : {cond.whenTrue.get(), cond.whenFalse.get()}) {
            const auto form = loopDecompose(*branch, ctx, constraints);
            if (!form) return false;
            if (form->hasTerms()) {
                constraints.push_back(loopFormConstraint(*form));
            } else if (form->constAbsTotal() > kLoopIntLimit) {
                return false;
            }
        }
        return true;
    }
    const auto form = loopDecompose(arg, ctx, constraints);
    if (!form) return false;
    if (form->hasTerms()) {
        constraints.push_back(loopFormConstraint(*form));
    } else if (form->constAbsTotal() > kLoopIntLimit) {
        return false;
    }
    return true;
}

std::optional<std::int64_t> loopPlainCounterOffset(
    const Expr& e, const SemaResult& sema, std::uint32_t counterBinding) {
    if (e.kind == NodeKind::Identifier) {
        const auto binding = loopBindingOf(sema, e.nodeId);
        if (binding && *binding == counterBinding) return std::int64_t(0);
        return std::nullopt;
    }
    if (e.kind != NodeKind::BinaryExpr) return std::nullopt;
    const auto& binary = static_cast<const BinaryExpr&>(e);
    if (!binary.left || !binary.right) return std::nullopt;
    if (binary.op == BinaryOp::Add) {
        if (const auto left =
                loopPlainCounterOffset(*binary.left, sema, counterBinding)) {
            if (const auto k = loopIntegralLiteral(binary.right.get())) {
                return *left + *k;
            }
        }
        if (const auto right =
                loopPlainCounterOffset(*binary.right, sema, counterBinding)) {
            if (const auto k = loopIntegralLiteral(binary.left.get())) {
                return *right + *k;
            }
        }
        return std::nullopt;
    }
    if (binary.op == BinaryOp::Subtract) {
        if (const auto left =
                loopPlainCounterOffset(*binary.left, sema, counterBinding)) {
            if (const auto k = loopIntegralLiteral(binary.right.get())) {
                return *left - *k;
            }
        }
    }
    return std::nullopt;
}

bool loopIsUnitStep(const Expr& e, const std::string& counterName) {
    if (e.kind == NodeKind::UpdateExpr) {
        const auto& update = static_cast<const UpdateExpr&>(e);
        return update.op == UpdateOp::Increment && update.operand &&
               update.operand->kind == NodeKind::Identifier &&
               static_cast<const Identifier&>(*update.operand).name ==
                   counterName;
    }
    if (e.kind != NodeKind::AssignmentExpr) return false;
    const auto& a = static_cast<const AssignmentExpr&>(e);
    if (!a.target || a.target->kind != NodeKind::Identifier ||
        static_cast<const Identifier&>(*a.target).name != counterName) {
        return false;
    }
    if (a.op == AssignOp::Add) {
        return a.value && a.value->kind == NodeKind::NumberLiteral &&
               static_cast<const NumberLiteral&>(*a.value).value == 1.0;
    }
    if (a.op != AssignOp::Assign || !a.value ||
        a.value->kind != NodeKind::BinaryExpr) {
        return false;
    }
    const auto& add = static_cast<const BinaryExpr&>(*a.value);
    if (add.op != BinaryOp::Add) return false;
    const auto isCounter = [&](const Expr* side) {
        return side && side->kind == NodeKind::Identifier &&
               static_cast<const Identifier&>(*side).name == counterName;
    };
    const auto isOne = [&](const Expr* side) {
        return side && side->kind == NodeKind::NumberLiteral &&
               static_cast<const NumberLiteral&>(*side).value == 1.0;
    };
    return (isCounter(add.left.get()) && isOne(add.right.get())) ||
           (isOne(add.left.get()) && isCounter(add.right.get()));
}

const Identifier* loopReceiverRoot(const Expr* e, const SemaResult& sema,
                                   std::uint32_t& rootBinding) {
    const Expr* current = e;
    while (current && current->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*current);
        if (member.optional || !member.object) return nullptr;
        current = member.object.get();
    }
    if (!current || current->kind != NodeKind::Identifier) return nullptr;
    const auto binding = loopBindingOf(sema, current->nodeId);
    if (!binding) return nullptr;
    rootBinding = *binding;
    return &static_cast<const Identifier&>(*current);
}

bool loopSameReceiver(const Expr* a, const Expr* b, const SemaResult& sema) {
    if (!a || !b || a->kind != b->kind) return false;
    if (a->kind == NodeKind::Identifier) {
        const auto left = loopBindingOf(sema, a->nodeId);
        const auto right = loopBindingOf(sema, b->nodeId);
        return left && right && *left == *right;
    }
    if (a->kind == NodeKind::MemberExpr) {
        const auto& left = static_cast<const MemberExpr&>(*a);
        const auto& right = static_cast<const MemberExpr&>(*b);
        return left.optional == right.optional &&
               left.property == right.property &&
               loopSameReceiver(left.object.get(), right.object.get(), sema);
    }
    return false;
}

// Every member link of the receiver chain must be a plain data field (the
// ArraySnapshotScan memberAllowed bar): evaluating the receiver once for
// the snapshot reference must not run a getter or a method.
bool loopReceiverChainPlain(const Expr* e, const SemaResult& sema) {
    const Expr* current = e;
    while (current && current->kind == NodeKind::MemberExpr) {
        const auto& member = static_cast<const MemberExpr&>(*current);
        if (member.optional || !member.object) return false;
        const Type* objectType = sema.typeOf(member.object->nodeId);
        if (objectType == nullptr) return false;
        Type base = loopBaseType(*objectType);
        if (base.isUnknown() || base.isError() || base.isNullish() ||
            base.isNullable() || base.isUnion()) {
            return false;
        }
        base = detail::stripNullish(base);
        if (base.isNullable() || base.isUnion()) return false;
        bool plain = false;
        if (const detail::ClassModel* cm = detail::classModelOf(base)) {
            if (!detail::findClassAccessor(*cm, member.property, true) &&
                !detail::findClassAccessor(*cm, member.property, false)) {
                const detail::ClassMemberModel* field =
                    detail::findClassMemberChain(*cm, member.property, nullptr);
                plain = field != nullptr && !field->isMethod &&
                        !field->isStatic && !field->isWeak &&
                        !field->isGetter && !field->accessor;
            }
        } else if (const detail::ObjectModel* om =
                       detail::objectModelOf(base)) {
            // No `objectModelUsed` requirement: structural-shape fields
            // are plain data by construction (see the stringReceiverChainPlain
            // twin in emit/control/control.cpp).
            if (!om->isInterface &&
                detail::ModelRegistry::get().objectUsable(om->label)) {
                const detail::ObjectFieldModel* field =
                    detail::findObjectField(*om, member.property);
                plain = field != nullptr && !field->isMethod &&
                        !field->optional;
            }
        }
        if (!plain) return false;
        current = member.object.get();
    }
    return current && current->kind == NodeKind::Identifier;
}

bool loopIsFromCharCodeCall(const Expr* e,
                            const std::function<bool(const std::string&)>&
                                hasValueBinding) {
    if (!e || e->kind != NodeKind::CallExpr) return false;
    const auto& call = static_cast<const CallExpr&>(*e);
    if (call.optional || !call.callee ||
        call.callee->kind != NodeKind::MemberExpr ||
        call.arguments.size() != 1 || !call.arguments.front() ||
        call.arguments.front()->kind == NodeKind::SpreadElement) {
        return false;
    }
    const auto& member = static_cast<const MemberExpr&>(*call.callee);
    return !member.optional && member.property == "fromCharCode" &&
           member.object && member.object->kind == NodeKind::Identifier &&
           static_cast<const Identifier&>(*member.object).name == "String" &&
           !hasValueBinding("String");
}

}  // namespace

std::optional<LoopInt64Plan> analyzeLoopInt64Promotion(
    const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& numericConsts,
    const ForStatement* forLoop, const WhileStatement* whileLoop,
    const std::function<std::optional<detail::Binding>(const std::string&)>&
        lookupBinding,
    const std::function<Type(const Expr&)>& effectiveTypeOf,
    const std::function<bool(const std::string&)>& hasValueBinding) {
    if ((forLoop == nullptr) == (whileLoop == nullptr)) return std::nullopt;
    const Stmt* body = forLoop ? forLoop->body.get() : whileLoop->body.get();
    const Expr* condition = forLoop ? forLoop->condition.get()
                                    : whileLoop->condition.get();
    if (!body || !condition ||
        condition->kind != NodeKind::BinaryExpr) {
        return std::nullopt;
    }
    // A `for` body may be one unbraced statement (the fold loop's shape);
    // a `while` body must be a block (its last statement is the step).
    if (!forLoop && body->kind != NodeKind::BlockStatement) {
        return std::nullopt;
    }
    // Head: plain counter test against an identifier/literal bound.
    const auto& head = static_cast<const BinaryExpr&>(*condition);
    const Expr* counterSide = nullptr;
    const Expr* boundSide = nullptr;
    bool inclusive = false;
    if (head.op == BinaryOp::LessThan) {
        counterSide = head.left.get();
        boundSide = head.right.get();
    } else if (head.op == BinaryOp::LessThanEqual) {
        counterSide = head.left.get();
        boundSide = head.right.get();
        inclusive = true;
    } else if (head.op == BinaryOp::GreaterThan) {
        boundSide = head.left.get();
        counterSide = head.right.get();
    } else if (head.op == BinaryOp::GreaterThanEqual) {
        boundSide = head.left.get();
        counterSide = head.right.get();
        inclusive = true;
    } else {
        return std::nullopt;
    }
    if (!counterSide || counterSide->kind != NodeKind::Identifier ||
        !boundSide) {
        return std::nullopt;
    }
    const auto& counterId = static_cast<const Identifier&>(*counterSide);
    const auto counterBinding = loopBindingOf(sema, counterId.nodeId);
    if (!counterBinding ||
        loopBaseType(effectiveTypeOf(counterId)).kind != TypeKind::Number) {
        return std::nullopt;
    }
    LoopInt64Plan plan;
    plan.loopNode = (forLoop ? forLoop->nodeId : whileLoop->nodeId);
    plan.counterName = counterId.name;
    plan.counterBinding = *counterBinding;
    plan.counterRep = &counterId;
    plan.boundInclusive = inclusive;
    if (boundSide->kind == NodeKind::Identifier) {
        const auto& boundId = static_cast<const Identifier&>(*boundSide);
        const auto binding = loopBindingOf(sema, boundId.nodeId);
        if (!binding || *binding == *counterBinding ||
            loopBaseType(effectiveTypeOf(boundId)).kind !=
                TypeKind::Number) {
            return std::nullopt;
        }
        const auto env = lookupBinding(boundId.name);
        if (!env || env->cell) return std::nullopt;
        plan.boundLiteral = false;
        plan.boundName = boundId.name;
        plan.boundBinding = *binding;
        plan.boundRep = &boundId;
    } else if (const auto literal = loopIntegralLiteral(boundSide)) {
        plan.boundLiteral = true;
        plan.boundValue = *literal;
    } else {
        return std::nullopt;
    }
    // Counter start / step.
    const BlockStatement* block =
        body->kind == NodeKind::BlockStatement
            ? &static_cast<const BlockStatement&>(*body)
            : nullptr;
    std::vector<const Stmt*> sites;
    if (forLoop) {
        if (!forLoop->init || !forLoop->update ||
            forLoop->init->kind != NodeKind::VariableDeclaration) {
            return std::nullopt;
        }
        const auto& vd =
            static_cast<const VariableDeclaration&>(*forLoop->init);
        if (vd.declarations.size() != 1) return std::nullopt;
        const auto& decl = vd.declarations.front();
        if (!decl || !decl->id || decl->id->kind != NodeKind::Identifier ||
            static_cast<const Identifier&>(*decl->id).name !=
                plan.counterName) {
            return std::nullopt;
        }
        const auto& declId = static_cast<const Identifier&>(*decl->id);
        const auto declBinding = loopBindingOf(sema, declId.nodeId);
        if (decl->nodeId != *counterBinding &&
            (!declBinding || *declBinding != *counterBinding)) {
            return std::nullopt;
        }
        const auto start = loopIntegralLiteral(decl->init.get());
        if (!start) return std::nullopt;
        plan.counterStart = *start;
        if (!loopIsUnitStep(*forLoop->update, plan.counterName)) {
            return std::nullopt;
        }
        if (block != nullptr) {
            for (const auto& stmt : block->body) {
                if (stmt) sites.push_back(stmt.get());
            }
        } else {
            sites.push_back(body);
        }
    } else {
        if (block == nullptr || block->body.size() < 2) return std::nullopt;
        const Stmt* last = block->body.back().get();
        if (!last || last->kind != NodeKind::expressionstatement) {
            return std::nullopt;
        }
        const auto& lastExpr =
            static_cast<const expressionstatement&>(*last).expression;
        if (!lastExpr || !loopIsUnitStep(*lastExpr, plan.counterName)) {
            return std::nullopt;
        }
        const auto env = lookupBinding(plan.counterName);
        if (!env || env->cell || env->global) return std::nullopt;
        for (std::size_t i = 0; i + 1 < block->body.size(); ++i) {
            if (block->body[i]) sites.push_back(block->body[i].get());
        }
    }
    if (sites.empty()) return std::nullopt;
    LoopAffineCtx ctx;
    ctx.sema = &sema;
    ctx.consts = &numericConsts;
    ctx.eff = effectiveTypeOf;
    ctx.counterBinding = *counterBinding;
    ctx.boundBinding = plan.boundLiteral ? 0 : plan.boundBinding;
    ctx.counterName = plan.counterName;
    const std::int64_t maxGoodOffset = inclusive ? -1 : 0;
    for (const Stmt* stmt : sites) {
        if (stmt->kind == NodeKind::EmptyStatement) continue;
        if (stmt->kind != NodeKind::expressionstatement) return std::nullopt;
        const auto& es = static_cast<const expressionstatement&>(*stmt);
        if (!es.expression || es.expression->kind != NodeKind::AssignmentExpr) {
            return std::nullopt;
        }
        const auto& assignment =
            static_cast<const AssignmentExpr&>(*es.expression);
        if (!assignment.target ||
            assignment.target->kind != NodeKind::Identifier || !assignment.value) {
            return std::nullopt;
        }
        const auto& targetId =
            static_cast<const Identifier&>(*assignment.target);
        const Type targetType = loopBaseType(effectiveTypeOf(targetId));
        if (targetId.name == plan.counterName ||
            (!plan.boundLiteral && targetId.name == plan.boundName)) {
            return std::nullopt;
        }
        // Append candidate: `s += fromCharCode(arg)` / `s = s + fromCharCode(arg)`.
        const Expr* appendCall = nullptr;
        if (assignment.op == AssignOp::Add) {
            appendCall = assignment.value.get();
        } else if (assignment.op == AssignOp::Assign &&
                   assignment.value->kind == NodeKind::BinaryExpr) {
            const auto& add =
                static_cast<const BinaryExpr&>(*assignment.value);
            if (add.op == BinaryOp::Add && add.left && add.right) {
                const auto isTarget = [&](const Expr* side) {
                    return side->kind == NodeKind::Identifier &&
                           static_cast<const Identifier&>(*side).name ==
                               targetId.name;
                };
                if (isTarget(add.left.get())) appendCall = add.right.get();
                else if (isTarget(add.right.get())) appendCall = add.left.get();
            }
        }
        // Append sites promote only in a `for` loop: a `while` counter is
        // written back after the loop, and a throwing `push_back` caught
        // outside it would leave the double counter stale. (A `for`
        // counter is loop-scoped, and the string target is updated in
        // place either way, so a throw observes identical state.)
        if (appendCall &&
            loopIsFromCharCodeCall(appendCall, hasValueBinding) &&
            targetType.kind == TypeKind::String) {
            if (!forLoop) return std::nullopt;
            if (!plan.stringTargetName.empty() &&
                plan.stringTargetName != targetId.name) {
                return std::nullopt;
            }
            if (!plan.accumulatorName.empty()) return std::nullopt;
            const auto& call =
                static_cast<const CallExpr&>(*appendCall);
            const Expr* arg = call.arguments.front().get();
            const Shape argShape =
                detail::classify(effectiveTypeOf(*arg)).shape;
            if (argShape != Shape::Number && argShape != Shape::Native &&
                argShape != Shape::Bool) {
                return std::nullopt;
            }
            plan.stringTargetName = targetId.name;
            ctx.stringTargetName = targetId.name;
            ctx.accumulatorName = plan.accumulatorName;
            const std::size_t before = ctx.invariants.size();
            (void)before;
            if (!loopDecomposeArg(*arg, ctx, plan.affineConstraints)) {
                return std::nullopt;
            }
            plan.appendNodes.insert(assignment.nodeId);
            continue;
        }
        // Accumulate candidate: `acc += site` / `acc = acc + site`.
        if (targetType.kind != TypeKind::Number) return std::nullopt;
        if (!plan.accumulatorName.empty() &&
            plan.accumulatorName != targetId.name) {
            return std::nullopt;
        }
        if (!plan.stringTargetName.empty()) return std::nullopt;
        const Expr* siteExpr = nullptr;
        if (assignment.op == AssignOp::Add) {
            siteExpr = assignment.value.get();
        } else if (assignment.op == AssignOp::Assign &&
                   assignment.value->kind == NodeKind::BinaryExpr) {
            const auto& add =
                static_cast<const BinaryExpr&>(*assignment.value);
            if (add.op == BinaryOp::Add && add.left && add.right) {
                const auto isAcc = [&](const Expr* side) {
                    return side->kind == NodeKind::Identifier &&
                           static_cast<const Identifier&>(*side).name ==
                               targetId.name;
                };
                if (isAcc(add.left.get())) siteExpr = add.right.get();
                else if (isAcc(add.right.get())) siteExpr = add.left.get();
            }
        }
        if (!siteExpr) return std::nullopt;
        const Expr* receiver = nullptr;
        const Expr* index = nullptr;
        if (siteExpr->kind == NodeKind::CallExpr) {
            const auto& call = static_cast<const CallExpr&>(*siteExpr);
            if (call.optional || !call.callee ||
                call.callee->kind != NodeKind::MemberExpr ||
                call.arguments.size() != 1 || !call.arguments.front()) {
                return std::nullopt;
            }
            const auto& member = static_cast<const MemberExpr&>(*call.callee);
            if (member.optional || member.property != "charCodeAt" ||
                !member.object) {
                return std::nullopt;
            }
            receiver = member.object.get();
            index = call.arguments.front().get();
        } else if (siteExpr->kind == NodeKind::IndexExpr) {
            const auto& bracket = static_cast<const IndexExpr&>(*siteExpr);
            if (bracket.optional || !bracket.object || !bracket.index) {
                return std::nullopt;
            }
            receiver = bracket.object.get();
            index = bracket.index.get();
        } else {
            return std::nullopt;
        }
        std::uint32_t rootBinding = 0;
        if (!loopReceiverRoot(receiver, sema, rootBinding) ||
            !loopReceiverChainPlain(receiver, sema) ||
            loopBaseType(effectiveTypeOf(*receiver)).kind !=
                TypeKind::String) {
            return std::nullopt;
        }
        const auto offset =
            loopPlainCounterOffset(*index, sema, *counterBinding);
        if (!offset || *offset > maxGoodOffset) return std::nullopt;
        if (forLoop && *offset < -plan.counterStart) return std::nullopt;
        if (plan.siteReceiver == nullptr) {
            plan.siteReceiver = receiver;
        } else if (!loopSameReceiver(plan.siteReceiver, receiver, sema)) {
            return std::nullopt;
        }
        if (plan.accumulatorName.empty()) {
            plan.accumulatorName = targetId.name;
            plan.accumulatorRep = &targetId;
            ctx.accumulatorName = targetId.name;
        }
        plan.minSiteOffset = std::min(plan.minSiteOffset, *offset);
        plan.accumulateNodes[assignment.nodeId] = *offset;
    }
    if (plan.appendNodes.empty() && plan.accumulateNodes.empty()) {
        return std::nullopt;
    }
    if (!plan.stringTargetName.empty()) {
        const auto env = lookupBinding(plan.stringTargetName);
        if (!env || env->cell) return std::nullopt;
    }
    if (!plan.accumulatorName.empty()) {
        const auto env = lookupBinding(plan.accumulatorName);
        if (!env || env->cell || env->global) return std::nullopt;
        const auto binding =
            plan.accumulatorRep
                ? loopBindingOf(sema, plan.accumulatorRep->nodeId)
                : std::nullopt;
        plan.accumulatorBinding = binding.value_or(0);
    }
    std::vector<LoopInt64Plan::Invariant> invariants;
    for (const auto& [binding, record] : ctx.invariants) {
        if (!plan.boundLiteral && binding == plan.boundBinding) continue;
        invariants.push_back(record);
    }
    std::sort(invariants.begin(), invariants.end(),
              [](const LoopInt64Plan::Invariant& a,
                 const LoopInt64Plan::Invariant& b) {
                  return a.binding < b.binding;
              });
    plan.invariants = std::move(invariants);
    return plan;
}

}  // namespace cp3
