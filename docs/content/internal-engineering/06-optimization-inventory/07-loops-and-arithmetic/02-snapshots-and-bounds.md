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

## DataView analysis

For recognized counted while loops over proven stable typed-array backing, the DataView lowering establishes the byte range before the loop and supplies a raw byte pointer. Matched `getUint8` reads use a direct byte load. Admitted `getFloat64` reads use a fixed-width `memcpy` so the C++ load does not require aligned backing. Other reads call the standard DataView helper.

The typed-array write plan similarly moves the bounds check before admitted fills and emits direct stores. It verifies the receiving view, bounded indices and compatible expressions before selecting that form.

## Unrolling

For admitted snapshot loops with short positive literal bounds up to 32, code generation can request full unrolling from Clang. Selected non-exact loops with literal bounds of at least 64 receive a four-way unroll hint on Clang 19 and later. These are native compiler hints.

Source: `src/codegen/src/emit/control/control.cpp`, `src/codegen/src/support/core/escape_analysis.cpp` and `src/language/typed-arrays/codegen_methods.cpp`.
