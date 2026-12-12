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
// Any unmodelled construct rejects (returns `nullopt`) rather than guessing.
//
// Consumption (hookup, deferred): `control.cpp` records
// `proof->checkedNode` in a `GeneratorState` set at loop emission;
// `assignment.cpp` (compound `x += 1`), `expr.cpp` (`x = x + 1` binary add,
// `x++` update) consult the set for their own node kind and emit the plain
// operator instead of `checked::add`/`checked::sub`. The returned node id is
// the `AssignmentExpr` for `+=`/`-=`, the inner `BinaryExpr` for `= x +- 1`,
// and the `UpdateExpr` for `x++`/`x--`.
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
