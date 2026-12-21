---
title: "Capacity and rolling storage"
---

## The counted-push reserve hint

A separate, equally narrow pass (`src/codegen/src/emit/misc/push_reserve.cpp`) recognizes a `while` loop with:

- a plain counter, a comparison against a known bound, and a unit increment of that same counter;
- exactly one push site in the body (a single side-effect-free conditional push may contribute an upper-bound reservation);
- a push receiver that is a plain array identifier with a single non-spread argument;
- no `break`/`continue`/nested loops/unrecognized calls.

When all of that holds, it emits one `::cp3::runtime::arrayReservePush(arr, bound - i)` **before** the loop — the vector allocates its capacity once instead of growing geometrically. It reserves *capacity*, never *length*; a failed reservation is ignored; `length` semantics are untouched; and a 256 MiB cap applies. Do not generalize it to arbitrary loops — the fail-closed checks exist so that the reservation never precedes an observable effect that otherwise would not have occurred.

## Multiple pushes, sparse pushes and fill loops

The emitter also reserves for arrays filled in lockstep and recognizes mutually exclusive push branches targeting one receiver. A counted integer push filtered by divisibility by a literal can reserve for the matching indices, using widened arithmetic and respecting signed bounds and empty ranges. A qualifying counted fill of a fresh array can become a resize-and-fill, removing repeated growth checks.

## Rolling rows for dynamic-programming tables

Dynamic-programming tables are often flat `H x W` arrays touched only through the current and previous rows. When the rolling-rows proof (`analyzeRollingRows`, same file) succeeds — a zero-push init loop that shrinks to `2 * W` pushes, nest accesses classified to rows `outer` and `outer - 1` only, post-loop reads of the final row only, and no unclassifiable use anywhere in the unit — the table keeps only two rows, and every classified index `row * W + col` is rewritten to `((row & 1) * W + col)` through the checked accessors on the shrunk buffer. Any use the proof cannot classify rejects the whole plan and the full table is kept.

Column expressions of the form `inner - invariant` (the knapsack shape) need the invariant's sign proven. A dominating `invariant <= inner` guard covers the lower bound (`col >= 0`); the upper bound needs `invariant >= 0` proven, either by constant evaluation to a non-negative value that is kept unit-wide (the invariant is unwritten everywhere), or — for a plain load such as `const wi: i64 = weights[i - 1]` — by an **element-range proof**: the source array starts from a literal whose elements are all provably non-negative, and a whole-unit classification of every write finds only pushes and plain element assignments whose values are provably non-negative under a small interval evaluator (literals, const identifiers, native unsigned ranges, `length`, `+`, `-`, `*`, `%`, ternary, and `parseTo<T>` range intersection; a user `parseTo` shadowing the builtin rejects the proof outright). Reads are unrestricted; any other write shape, a rebinding of the array handle, or an escape of the array rejects. This admits the `dp-algorithms` Phase C knapsack, whose weights are filled with `1 + parseTo<i64>(r % 50)` in `[1, 50]`: median 42.5 ms to 22.2 ms, oracle-exact.

Source: `src/codegen/src/emit/misc/push_reserve.cpp`, `src/codegen/src/emit/control/control.cpp` and `src/codegen/src/support/core/escape_analysis.cpp` (`analyzeRollingRows`).
