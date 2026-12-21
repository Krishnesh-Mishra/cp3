---
title: "Reference counting and allocation pools"
---

## Values versus references

CP3 has two kinds of types:

- **Value-shaped** — `f64`, `bool`, native scalars, enums, and literals. Copied by value. No allocation, no lifetime question.
- **Reference-shaped** — class instances, arrays, closures, and several runtime values. Behave like JavaScript references: sharing one handle is sharing one object; copying copies the handle, not the object graph.

The ordinary reference handle is `Ref<T>`, which is literally `std::shared_ptr<T>` (`src/runtime/include/cp3/core/value.hpp`). The control block uses atomic reference counting, so handles can be copied and released across supported thread boundaries. Those atomics protect **ownership bookkeeping only** — they do not serialize access to the object's fields.

Objects are allocated with `makeRef<T>(args...)`, which calls `std::allocate_shared` through CP3's `RefPoolAllocator`: a thread-local, bounded free list (at most 2 MiB of cached blocks per thread per specialization) that can reuse a released block for a later allocation **of the same type**. The control block is still created and the count is still atomic — the pool is block reuse, not a bump arena, and it does not change lifetime semantics.

## LocalRef: non-atomic counting

Some classes qualify for `LocalRef<T>` — a handle with a **plain (non-atomic) owner count**, same shared-ownership semantics, same last-owner destruction, with thread confinement enforced by a compilation-unit gate.

The allocation holds a single `size_t` owner count next to the object, with any padding required by the object's alignment. The handle holds a pointer to this allocation. There is no separate weak-owner counter for this representation.

The gate is deliberate and coarse (`analyzeEscapeAllocations`, `src/codegen/src/support/core/escape_analysis.cpp`): a compilation unit disqualifies itself entirely if it contains any worker/parallel boundary marker, any weak-reference use, any interface declaration, any exported value, or any inheritance. Eligible non-exported, non-generic classes in a clean unit use `LocalRef` instead of `Ref`; one disqualifying feature reverts all of them to atomic `Ref`. It is a compilation-unit decision, not a per-object escape proof — do not infer representation from syntax; inspect generated C++ (`makeRef` vs `makeLocalRef`, `Ref<` vs `LocalRef<`).

When both an escape-analysis proof and a cycle-capable classification apply to one class, **`CycleRef` wins** over `LocalRef` in the generated spelling.

The unit-wide gate was later refined so that shapes which provably never share — identity-preserving borrowing, where a handle is forwarded without copying ownership — no longer poison the whole unit by themselves. A genuinely sharing shape (an escape, a capture, a cross-thread handoff) still reverts every class in the unit to atomic `Ref`, and the decision remains unit-wide and fail-closed.

Counted-handle optionals use a related representation: an optional over a proven counted handle can use the `OptionalHandle` spelling instead of a full shared-pointer optional, removing a control-block touch per copy. Nullish coalescing, destructuring, and truthiness keep their ordinary semantics; the spelling is visible only in generated C++.

## Allocation reuse

Supported compiler and generated-program builds use mimalloc. The bounded reference-object pool reuses blocks while retaining normal construction, destruction and ownership behavior. The representation of a counted optional can exploit the handle's null state.

Source: `src/runtime/include/cp3/core/value.hpp` and `src/codegen/src/support/core/escape_analysis.cpp`.
