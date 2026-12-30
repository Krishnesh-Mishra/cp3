---
title: "Loop snapshots and bounds checks"
---

## Snapshot gates and loop versioning

Array and string loop snapshots take a raw data pointer before the loop so indexed access inside the body can skip per-access container work. When the snapshot's entry-range proof cannot be established by the loop header itself, each access additionally carries a gate test — a boolean computed once before the loop steps to the checked path.

**Gate versioning** removes that per-access test from the hot loop. When one enclosing branch can establish every plan's gate, the loop is emitted twice: in the gate-proven copy, snapshots are registered as versioned and the dispatchers read the raw pointer directly; in the `else` copy, it is the ordinary gated emission, unchanged. The emitter scopes the snapshot facts to the selected loop copy.

Versioning is skipped where duplication is not sound or not worthwhile: fast/DataView scopes, rolling-row loops, int64-counter loops (which return through their own emission path), and large bodies (over 64 statements). Measured on `embedding-cosine-search`, the median fell from 37.6 ms to 29.1 ms; `spectral-norm` was verified firing in the generated C++ with oracle-exact output.

Snapshot plans also admit **loop-invariant identifier bounds** (`while (p < hi)`) and **two-counter conjunction conditions** (`while (i < mid && j < hi)` — the merge-sort shape), behind entry gates (`bound <= size`, plus a sign conjunct for signed bounds) inside the same gate/versioning machinery. A statement-level sole-increment finder admits branch increments while rejecting increments in nested loops or expressions, and a matching access after the increment in the same iteration rejects the plan (the counter is no longer condition-proven there). One plan per receiver: the second counter's sites on the same receiver keep checked accessors. On `sort-big` this took the median from 282 ms to 241 ms.

## Invariant access and prefetch

The snapshot planner hoists stable data and size reads before a loop under its entry guard. Volatile plans refresh their facts and unsupported accesses retain checks. The index analysis recognizes selected forward and reverse counters, constant offsets, and some invariant-base expressions. A folded base must itself be valid before the loop forms the pointer. Selected stable for-loop plans with a proved literal start emit guarded `__builtin_prefetch` under Clang or GCC. Volatile plans and while-loop prefetches are excluded.

### Integer bounds and empty loops

The top-level `i64` loop analysis folds division only for in-range integral operands with a nonzero divisor and no remainder. A fractional intermediate could change a later integer bound. For example, native `5 / 2` truncates to 2, so `10 - half * 2` gives 6.

A snapshot gate checks whether the loop can enter before evaluating a checked index base. For `while`, the gate tests the full condition, including both sides of a conjunction. For a counted `for` loop, it compares the known start plus the condition offset against the strict bound before the counter comes into scope. An empty loop therefore skips arithmetic that could overflow in the body.

Both `numeric-loop` CLI cases passed. They check the quotient-derived limit, iteration count and sum, and an overflowing base on an empty `while` revisit and an empty `for` loop.

## DataView analysis

For a counted `while` loop starting at zero, the compiler checks that the bound fits the backing array and that a single read uses a matching `new DataView(array.buffer)`. Explicit view offsets, aliases, exports and reassignments block this proof. A reference hidden in a class method or type assertion disqualifies the affected binding.

The loop checks the byte range once before a direct `getUint8(i)` load or, on little-endian targets, a fixed-width `memcpy` for `getFloat64(i * 8, true)`. A byte read can feed a built-in integer conversion such as `parseTo<i64>`. Other reads keep the checked DataView helper.

The typed-array fill proof follows resolved bindings and accepts unshadowed `parseTo` conversions when the operand range is exactly representable. A qualifying fill covers the full allocation at a single write site and uses direct stores. The reduction can reuse a proven element range for `Float64Array` or for integral `Uint8Array` values from 0 through 255.

Reassociation requires a separate proof. The `f64` accumulator must start at positive zero and the bound on every partial sum's magnitude, scaled by the element's fractional precision, must stay below 2⁵³. The `data-view-reductions.cp3` fixture checks converted fills, a shifted view and a sum starting at 2⁵³ where each addition of `1.0` rounds back to the initial value.

## Unrolling

For admitted snapshot loops with short positive literal bounds up to 32, code generation can request full unrolling from Clang. Selected non-exact loops with literal bounds of at least 64 receive a four-way unroll hint on Clang 19 and later. These are native compiler hints.

Source: `src/codegen/src/emit/control/control.cpp`, `src/codegen/src/support/core/escape_analysis.cpp` and `src/language/typed-arrays/codegen_methods.cpp`.
