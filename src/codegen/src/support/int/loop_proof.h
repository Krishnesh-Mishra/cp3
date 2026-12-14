// =============================================================================
// src/codegen/src/support/int/loop_proof.h - counted-loop condition proof:
// the unit `+= 1` / `= x + 1` step of a counted loop cannot overflow, so its
// native `checked::add` (resp. `checked::sub`) is dead and may be dropped.
//
// For a native-integer counter `x` and bound `B`, if the loop head tests
// `x < B` (or the mirrored `B > x`) then every iteration that executes the
// increment still has `x < B` (see the .cpp header for the full argument), so
// `x + 1 <= B <= MAX` for *any* `B` of the type and the checked add can never
// trap. The `<=` form needs `B + 1 <= MAX`, which v1 admits only for a literal
// bound; the `-1` forms mirror (`x > B` any `B`, `x >= B` literal with
// `B - 1 >= MIN`). `break`/`continue` cannot invalidate the proof: an
// increment skipped by either never executes, and a `continue` that reaches
// an increment (a `for` header step) runs it with `x` unchanged since the head
// test that admitted the iteration.
//
// The scan is fail-closed and deliberately narrow (v1):
//   * `x` is a plain local native-integer binding (i8..i128/u8..u128/usize/
//     isize): not a module global, not a shared `Cell<T>`, not a function
//     parameter, not a `ref` parameter, and not captured by any nested
//     frame. Parameter counters never prove in v1: parameters are excluded
//     from cellification (detail/class/captures.h), so a pre-loop closure
//     capturing a parameter counter and writing it (called directly, or
//     fired across an `await` in the body) would defeat the proof while
//     `cell == false` - only local declarator counters prove (a captured
//     and reassigned declarator becomes a `Cell<T>` and is rejected above).
//     These facts are reported through `CounterFactsFn`, because only the
//     emitting `Generator` knows them (env scopes, captures, parameter
//     lists). Anything else could be written by a call in the body between
//     the head test and the increment.
//   * the condition is exactly `x < B` / `x <= B` / `x > B` / `x >= B` (or a
//     mirror), with `B` a same-type identifier never written in the body, or
//     an integer literal exactly representable in `x`'s type (plus the `+-1`
//     margin for the inclusive forms);
//   * the body's only write to `x` is the unit step itself (`x = x + 1`,
//     `x = 1 + x`, `x += 1`, `x++`, and the `-1` mirrors; step literal exactly
//     1), outside any nested loop or nested frame; for a `for` loop the step
//     is the header update and the body writes `x` not at all;
//   * `x` is not referenced inside a nested arrow/function in the body, no
//     tracked name is shadow-declared in the body, `B` is never written in
//     the body, and neither `x` nor `B` reaches a callee through a `ref`
//     parameter. `B` is not passed as a call/`new` argument at all. Sole
//     refinement, for the counter only: `x` may appear as a bare argument
//     to a direct call of a single same-unit `function` declaration
//     (identifier callee resolving via sema to that declaration - not
//     shadowed, imported, overloaded, generic, async, rest-parameterised,
//     a method, or a `new` target) whose corresponding parameter is
//     by-value and of the counter's own plain native-integer type (see
//     the .cpp; cp3 locals have no address-of channel other than `ref`
//     parameters, and a by-value native integer is a copy);
//   * `do { ... } while` never proves: the body runs before the first test.
//   * Accumulator extension (same entry points): on an upward
//     single-counter proof whose bound is a non-negative integer literal
//     `B`, the body's only write to a second plain local `acc` (same
//     counter-facts predicate) may be the mod-fold `acc = (acc + x) % C`
//     (or the subtract mirror `acc = (acc - x) % C`), `x` the counter and
//     `C` a positive integer literal. When the hookup proves the exact
//     entry values (`CounterBindingFacts::initKnown`): `acc` starts in
//     `[0, C)` and `x` starts `>= 0`, every fold write sees `acc` in that
//     range (init, or the previous fold's result - the fold is the only
//     write, and a fold skipped by a guard keeps the in-range value), so
//     with `x <= B` (strict) resp. `B + 1` (inclusive) at the fold the
//     checked add/sub cannot trap provided `(C-1) + xMax <= MAX(accType)`
//     (subtract: `<= -MIN(accType)`, signed types only; the result then
//     stays in `[-(C-1), C-1]`). The fold's inner add/sub node is reported
//     in `secondCheckedNode`; the `% C` itself is untouched (expr.cpp's
//     plain const-divisor path). Identifier bounds/`C`, downward counters,
//     unsigned subtract, and any other `acc` write or by-value hand-off
//     reject only the extension - the counter proof itself is unaffected.
//   * LCG extension (same entry points): on an upward single-counter
//     proof (never a downward or two-counter proof), the body's only
//     write to a second plain local `s` (same counter-facts predicate as
//     the counter; `s`'s native type is independent of the counter's)
//     may be the recurrence `s = (s * A + C) % K` (either operand order
//     in the mul and the add), or the bare product `s = (s * A) % K`.
//     `A`/`C`/`K` are integer literals via `parseBoundLiteral` (the
//     scan's only const spelling - no const-identifier resolution):
//     `A > 0`, `K > 0`, `C >= 0` when the add is present. When the hookup
//     proves the exact entry value (`CounterBindingFacts::initKnown`):
//     `s` starts in `[0, K)`, every recurrence write sees `s` in that
//     range (init, or the previous `% K` result - the recurrence is the
//     only write, and a write skipped by a guard keeps the in-range
//     value), the dividend `s * A + C` is non-negative, and the `% K`
//     result lands back in `[0, K)`. With `A * (K - 1) + C <= MAX(sType)`
//     (checked overflow-free in `unsigned __int128`; `A`, `C` and
//     `K - 1` must also be representable in `sType`) neither the checked
//     mul nor the checked add can trap; the `% K` itself is untouched.
//     Unlike the fold, the recurrence never reads the counter, so no
//     counter-bound or counter-init fact is needed. The mul node is
//     reported in `lcgMulNode`, the add node (when present) in
//     `lcgAddNode` - distinct fields, since `secondCheckedNode` is the
//     accumulator fold's / two-counter down-step's node and the
//     recurrence needs two nodes of its own (the extensions are mutually
//     exclusive in v1: an LCG proof never sets `secondCheckedNode`).
//     Any other `s` write or by-value hand-off rejects only the
//     extension. The `& M` masking spelling is not admitted in v1 (only
//     `% K`).
// Any unmodelled construct rejects (returns `nullopt`) rather than guessing.
//
// Consumption (hookup, deferred): `control.cpp` records
// `proof->checkedNode` (and `proof->secondCheckedNode` - the down-counter
// step in two-counter proofs, the accumulator fold's inner add/sub node in
// accumulator proofs) in a `GeneratorState` set at loop emission - the
// `for` site must insert `secondCheckedNode` too (the `while` site already
// does), and both sites must populate the `initKnown` facts below before
// any accumulator or LCG proof can fire. LCG proofs additionally need
// both sites to insert `proof->lcgMulNode` / `proof->lcgAddNode` (queued
// hookup: neither site inserts them yet, so an LCG proof currently
// changes no lowering);
// `assignment.cpp` (compound `x += 1`), `expr.cpp` (`x = x + 1` binary add,
// `x++` update) consult the set for their own node kind and emit the plain
// operator instead of `checked::add`/`checked::sub`. The returned node id is
// the `AssignmentExpr` for `+=`/`-=`, the inner `BinaryExpr` for `= x +- 1`,
// and the `UpdateExpr` for `x++`/`x--`. Queued consumer change for the
// LCG mul node: `expr.cpp`'s proven-set bypass currently covers only
// `Add`/`Subtract` (plain `+`/`-`); it must also bypass `Multiply` with
// the plain `*` operator for `lcgMulNode` to take effect (the add node
// already rides the existing `Add` bypass once inserted).
//
// Placement note: house style puts private headers under `src/detail/`
// (cf. `detail/int/top_int64_scan.h`); this header lives beside its `.cpp`
// under `support/int/` per the task scope for this change - relocate it to
// `detail/int/loop_proof.h` during hookup if preferred (one include line).
// =============================================================================
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"

namespace cp3 {
namespace detail {

// One proven increment whose checked add/sub cannot fire.
struct LoopOverflowProof {
    // The node whose `checked::add`/`checked::sub` is dead: see the header
    // comment for which node kind each surface form records.
    std::uint32_t checkedNode = 0;
    // Sema declaration id of the counter binding (`resolvedBindings` value).
    std::uint32_t counterBinding = 0;
    // +1 for an upward (<, <=) loop, -1 for a downward (>, >=) loop.
    int step = 0;
    // Second proven node. Two-counter proofs (`up < down` with `up`
    // stepping +1 and `down` stepping -1 in the body): `down`'s step node,
    // dead for the same head-test reason as `checkedNode`. Accumulator
    // proofs: the fold's inner add/sub `BinaryExpr` node (see the header
    // comment). The two uses are mutually exclusive (an accumulator proof
    // needs a literal upward bound, a two-counter proof a stepping
    // variable bound), and consumers insert both ids alike. Empty for
    // every plain single-counter proof.
    std::optional<std::uint32_t> secondCheckedNode;
    // LCG-extension nodes (`s = (s * A + C) % K`): the recurrence's inner
    // mul `BinaryExpr`, and its add `BinaryExpr` when the `+ C` is present
    // (empty for the bare `s = (s * A) % K` form). Distinct fields rather
    // than a reuse of `secondCheckedNode`: that slot is the accumulator
    // fold's (and the two-counter down-step's), and the recurrence needs
    // two nodes of its own because both its checked mul and its checked
    // add are dead. In v1 the extensions are mutually exclusive (an LCG
    // proof never sets `secondCheckedNode` and vice versa), so a proof
    // carries at most one extension's nodes. Consumers must insert these
    // ids into the same proven set as `checkedNode`/`secondCheckedNode`
    // (queued hookup - see the header comment); until they do, an LCG
    // proof changes no lowering. Empty for every non-LCG proof.
    std::optional<std::uint32_t> lcgMulNode;
    std::optional<std::uint32_t> lcgAddNode;
};

// What only the emitting `Generator` can say about a counter binding: env
// scope membership (`found`/`global`), the shared-cell lowering (`cell`,
// `Generator::isCell`), parameter-ness (`isParam`), `ref`-parameter-ness
// (`refParam`), and capture by a nested frame (`captured`). The scan proof
// needs `found && !global && !cell && !isParam && !refParam && !captured`;
// every other combination keeps the checked arithmetic.
//
// `isParam` defaults to true on purpose (fail-closed API): sema exposes no
// param-vs-declarator discriminator to the scan (`SymbolInfo` carries no
// kind, and there is no node-kind map), so the hookup lambda must
// affirmatively clear it for declarator counters - via
// `collectParamBindings` membership, exactly like `refParam`. A lambda that
// forgets therefore proves nothing instead of proving parameter counters.
// `captured` defaults to false: in v1 declarator soundness does not depend
// on it (a captured-and-reassigned declarator is a cell, rejected above;
// a read-only capture copies in cp3 semantics and cannot write the local),
// while the parameter-capture hole is closed by the `isParam` rejection.
// The hookup computes `captured` from its capture tables (the counter
// binding referenced from any nested frame in the enclosing function); the
// scan already rejects references inside frames nested in the loop body.
struct CounterBindingFacts {
    bool found = false;
    bool global = false;
    bool cell = false;
    bool isParam = true;
    bool refParam = false;
    bool captured = false;
    // Exact entry-value facts for the accumulator and LCG extensions:
    // when the hookup proves the exact integer value this binding holds
    // at loop entry (at the first head test of a `while`, after the
    // header init of a `for`), it sets `initKnown` with that value
    // spelled as sign + magnitude (the `parseBoundLiteral`
    // representation). Anything not exactly proven leaves
    // `initKnown == false` and the extensions stay silent. The hookup
    // owns invalidating the value on any intervening write between
    // declaration and loop entry; a stale value here would void the
    // extension proof that reads it (the counter proof above never reads
    // these fields, so existing proofs are unaffected either way).
    bool initKnown = false;
    bool initNegative = false;
    unsigned __int128 initMagnitude = 0;
};

// `(counter name, counter sema declaration id) -> facts`. `declNodeId` is the
// `resolvedBindings` value for a use of the counter (the declaration node).
using CounterFactsFn =
    std::function<CounterBindingFacts(const std::string&, std::uint32_t)>;

// The proof for a `while` loop: the sole write to the counter in the body
// must be the unit step. `nullopt` = no proof (keep the checked lowering).
std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const WhileStatement& loop, const SemaResult& sema,
    const CounterFactsFn& facts);
// The proof for a classic `for`: the header update must be the unit step and
// the body must not write the counter at all.
std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const ForStatement& loop, const SemaResult& sema,
    const CounterFactsFn& facts);
// Kind dispatch: `WhileStatement`/`ForStatement` as above; every other kind
// (including `DoWhileStatement`) is rejected.
std::optional<LoopOverflowProof> loopProvenNoOverflowIncrement(
    const Node& loop, const SemaResult& sema, const CounterFactsFn& facts);

// Every declaration-level id of a `ref` parameter in the unit (both the
// `Parameter` node id and its identifier node id, so the hookup set matches
// whichever node sema keys `resolvedBindings` by). The hookup populates a
// `GeneratorState` member with this once per unit and answers
// `CounterBindingFacts::refParam` from it. Covers function/arrow parameters
// (the structural walk) and method/constructor/accessor parameters (the
// walk does not descend class bodies, so those are scanned directly);
// arrows nested inside method bodies are not covered in v1 - see the .cpp.
std::unordered_set<std::uint32_t> collectRefParamBindings(const Program& program);

// Every declaration-level id of *any* parameter in the unit (same both-ids
// convention as above). The hookup populates a sibling `GeneratorState` set
// with this once per unit (under the same populated gate) and answers
// `CounterBindingFacts::isParam` from it: present in the set = parameter =
// never proves in v1. Same coverage caveat: arrows nested inside method
// bodies are not covered in v1.
std::unordered_set<std::uint32_t> collectParamBindings(const Program& program);

}  // namespace detail
}  // namespace cp3
