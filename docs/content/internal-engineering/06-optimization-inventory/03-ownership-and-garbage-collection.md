---
title: Ownership and garbage collection
---
CP3 manages object lifetimes with deterministic reference counting for ordinary object graphs and localized trial deletion for eligible cycles. Runtime internals can also use non-owning handles.

The applicable mechanism determines the lifetime, cost, and collection behavior of an object.

## The three mechanisms

| Mechanism | Applies to | Cost profile |
| --- | --- | --- |
| `Ref<T>` — atomic reference counting | The default for class instances, arrays, and closures | Retains and releases are atomic operations on the control block; the object is destroyed exactly when the last handle is released |
| `CycleRef<T>` — Bacon–Rajan trial deletion | Cycle-capable class islands the compiler proves collector-safe | One allocation carries the object and its bookkeeping; collection happens at event-loop safe points, never inside a macrotask |
| Internal non-owning handles | Runtime observers and callbacks | A read acquires a strong handle if the target is still alive |

If none of these apply (an unprovable cycle of opaque edges), the compiler rejects the program at compile time (CP3401) rather than fall back to a global collector. That is the trade CP3 makes: there is no invisible tracing pass, ever.

## Values versus references

CP3 has two kinds of types:

- **Value-shaped** — `f64`, `bool`, native scalars, enums, and literals. Copied by value. No allocation, no lifetime question.
- **Reference-shaped** — class instances, arrays, closures, and several runtime values. Behave like JavaScript references: sharing one handle is sharing one object; copying copies the handle, not the object graph.

The ordinary reference handle is `Ref<T>`, which is literally `std::shared_ptr<T>` (`src/runtime/include/cp3/core/value.hpp`). The control block uses atomic reference counting, so handles can be copied and released across supported thread boundaries. Those atomics protect **ownership bookkeeping only** — they do not serialize access to the object's fields.

Objects are allocated with `makeRef<T>(args...)`, which calls `std::allocate_shared` through CP3's `RefPoolAllocator`: a thread-local, bounded free list (at most 2 MiB of cached blocks per thread per specialization) that can reuse a released block for a later allocation **of the same type**. The control block is still created and the count is still atomic — the pool is block reuse, not a bump arena, and it does not change lifetime semantics.

## Array storage behind a reference

`makeArray` creates shared, contiguous array storage. Eligible numeric arrays keep their first four elements in that storage object. Other arrays use a vector, and inline arrays allocate a backing buffer when they outgrow the inline slots. Aliases share the same storage and observe writes through either handle.

- `push` on a counted, proven loop can reserve capacity once (see [Escape analysis](./01-escape-analysis.md#the-counted-push-reserve-hint)).
- `reserve` is available when the required capacity is known in advance.
- For hot paths over fixed-width data, typed arrays (including `Float64Array`, `DataView`, and `ArrayBuffer`) store raw binary with **no per-element references** — the lowest-overhead storage form CP3 provides when the data shape permits it.

## LocalRef: non-atomic counting

Some classes qualify for `LocalRef<T>` — a handle with a **plain (non-atomic) owner count**, same shared-ownership semantics, same last-owner destruction, no thread-confinement caveat **enforced by construction** (the compiler emits it only under a unit-level gate).

The allocation holds a single `size_t` owner count next to the object, with any padding required by the object's alignment. The handle holds a pointer to this allocation. There is no separate weak-owner counter for this representation.

The gate is deliberate and coarse (`analyzeEscapeAllocations`, `src/codegen/src/support/core/escape_analysis.cpp`): a compilation unit disqualifies itself entirely if it contains any worker/parallel boundary marker, any weak-reference use, any interface declaration, any exported value, or any inheritance. Eligible non-exported, non-generic classes in a clean unit use `LocalRef` instead of `Ref`; one disqualifying feature reverts all of them to atomic `Ref`. It is a compilation-unit decision, not a per-object escape proof — do not infer representation from syntax; inspect generated C++ (`makeRef` vs `makeLocalRef`, `Ref<` vs `LocalRef<`).

When both an escape-analysis proof and a cycle-capable classification apply to one class, **`CycleRef` wins** over `LocalRef` in the generated spelling.

The unit-wide gate was later refined so that shapes which provably never share — identity-preserving borrowing, where a handle is forwarded without copying ownership — no longer poison the whole unit by themselves. A genuinely sharing shape (an escape, a capture, a cross-thread handoff) still reverts every class in the unit to atomic `Ref`, and the decision remains unit-wide and fail-closed.

Counted-handle optionals use a related representation: an optional over a proven counted handle can use the `OptionalHandle` spelling instead of a full shared-pointer optional, removing a control-block touch per copy. Nullish coalescing, destructuring, and truthiness keep their ordinary semantics; the spelling is visible only in generated C++.

## Closure captures and lifetime extension

A capture that is never reassigned can be copied into the closure environment (a small scalar capture is often stored inline). A captured binding that **is** reassigned lowers to a shared **cell** (`Cell<T>` in `value.hpp`): the enclosing function and every closure observe one box, which is the source-level fact CP3 preserves. The box is allocated when the first reassigned capture is created, and lives as long as any capturing closure survives.

Consequently, an escaping closure retains every captured value, including large objects that are not obviously part of the closure state. This is the most common source of accidental retention in CP3 programs, and it means that leaving lexical scope is not, by itself, a lifetime proof.

## Cycles and reachability

1. **Provable islands are reclaimed automatically.** At compile time, the compiler builds the whole-program strong-reference graph (class fields, inherited statics, arrays, collections, unions, closures at the type level) and computes strongly connected components. A component of size > 1, or a class with a self-edge, is **cycle-capable**; a class is **collector-eligible** only when every strong edge is a walkable handle (a direct class handle or an optional of one) to another eligible class, and no edge is opaque (an interface the compiler cannot enumerate, a type parameter, an opaque object field, a `ConcurrentMap` payload).
2. **Unsupported owning cycles can produce CP3401.** The diagnostic identifies a cycle whose fields the collector cannot walk. Ordinary class references remain owning references, so keeping a child alive also preserves any parent it owns.

The collector uses thread-local trial deletion. A surviving `CycleRef` release queues a suspect. External owners preserve their targets and the candidates reachable along strong edges. Other islands in the same batch can still be reclaimed. The live scan reuses the candidate workspace. Each pass clears trial counts on surviving controls, and the collector keeps control blocks alive while it destroys the collected members. [Bacon and Rajan’s cycle-collection paper](https://citeseerx.ist.psu.edu/document?doi=bbc24d224416a66bb0431194a85ea9139bd18ce6&repid=rep1&type=pdf)

The runtime slices candidate visitation using a 4,096-node limit and a 200 µs clock check. A move or release that invalidates a paused trial causes the collector to retry from fresh counts. A destroyed candidate's control block stays available until that snapshot is discarded. Ordinary posted tasks and timers offer a collection point after microtasks drain, and the main run loop does the same after external callbacks return. The idle loop can continue a paused trial before it waits. Preparing candidates, finding survivors, and destroying objects still need separate budgeting. The final drain runs to completion without polling the tick clock.

The event pump caches the collector pointer for one invocation of the loop. The first queued suspect activates it. This keeps the acyclic callback path free of per-callback thread-local lookups.

In a separate ten-pair runtime probe with identical node layouts, one million strong islands took 462.6 ms and 5.21 MiB, while the explicit-weak back-link variant took 218.2 ms and 4.92 MiB. Both released two million objects. The proposed 3% overhead target remains open.

If a suspect's last strong reference goes away between trials, the runtime removes it from the queue immediately. The control block can then be freed as soon as its weak observers are gone. A paused trial retains its existing queue ownership until it can resume safely.

## Model exclusions

- **Not tracing.** Nothing scans the heap. The collector does not use reachability from a source variable by itself; it uses reference counts and island proofs, and only for classified types.
- **Not zero-cost reference counting.** Every handle copy is atomic work (or plain-count work, for `LocalRef`). Hot paths with heavy churn incur this cost; generated code should be inspected with `--show-runtime` and measured with benchmarks before performance problems are attributed to the model.
- **Not escape analysis.** Escape analysis ([next chapter](./01-escape-analysis.md)) can remove the allocation entirely for proven-local objects. It is an optimization; the reference-counting semantics above are the contract.
- **Not destruction-order guarantees.** Sibling objects with no owning relation are not destroyed in a specified order. If cleanup order matters, say so with a scoped API or explicit cleanup.
- **Not thread synchronization.** Atomic counts keep handles safe to copy; they do not make fields safe to mutate concurrently. Cross-thread sharing needs a protocol ([Async non-blocking I/O](./02-async-and-promises.md), thread safety).

## Inspecting the model

To verify a claim about a specific program:

1. Compile with `--show-runtime` and read the generated C++: `Ref<` vs `LocalRef<` vs `CycleRef<` at construction sites tells you which path the compiler chose.
2. Look for `stack_object_` locals — evidence escape analysis fired (see [Escape analysis](./01-escape-analysis.md)).
3. Runtime unit tests pin the collector contract (`src/runtime/tests/cycle_test.cpp`): an unreachable island is freed, a reachable one is not, a weak read after collection is `undefined`, and a budgeted pass resumes where it stopped.

## Allocation and ownership performance

| Implemented | Eligibility and guarantees |
| --- | --- |
| mimalloc | Supported compiler and generated-program builds link the allocator. CP3 ownership and destructor rules still govern which values are released. |
| `LocalRef` | Eligible classes in compilation units without excluded sharing or observation features use non-atomic counts. See [Escape analysis](./01-escape-analysis.md#thread-confined-localref) for the eligibility conditions. |
| Selective trial deletion | Compile-time cycle classification limits tracking to eligible cycle-capable types. Expired candidates unlink promptly outside a paused trial. A live island no longer blocks the collection of unrelated garbage in the same batch. |
| Inline small arrays | Eligible arrays keep a 64-byte inline budget with a four-element minimum, then grow a contiguous buffer. Aliases keep the same backing object. |
| `OptionalHandle` spellings | Optionals over counted handles avoid full shared-pointer optionals; observable semantics are unchanged. |
| Compact cycle objects | The control block knows the concrete type and calls its visitor directly. A generated instance keeps a back-link for `return this`. The type stamp fits in the control block padding on x64. During construction, `instanceof` on `this` still sees a zero stamp until the back-link is installed. |
| Releasing a queued suspect | After decrement, a purple object with surviving owners and zero trial count is already queued. The release can return immediately. Final owners, objects under trial and all other colors keep the full release logic, including trial invalidation and deferred reclamation. |
| Pooled cycle control blocks | `CycleControlOf<T>` allocations go through a thread-local bounded free list mirroring the `Ref` pool (placement-new on take, destructor on return, cross-thread adopt-on-free), instead of one malloc/free per node. |
| Inlined suspect transition | The White→Purple suspect enqueue on `CycleRef` release inlines into the header (cached collector pointer + verbatim linking) with the out-of-line path only for first use per thread; the safe-point collection check inlines to a no-work early-out. |

Open work includes finer-grained ownership proofs, bounded allocator-pool experiments, and closure-context consolidation. [Memory optimization candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#memory-optimisation)

Ownership-layout proposals that were ruled out are recorded in the [decision log](https://github.com/Krishnesh-Mishra/cp3/blob/master/docs/.rough/DECISIONS.md#rejected-optimization-proposals).

## Related pages

- [Escape analysis](./01-escape-analysis.md) — removing allocations the compiler can prove are local
- [Async non-blocking I/O](./02-async-and-promises.md) — one event loop per thread, and where the collector runs
- [Classes and interfaces](../../language/04-values-and-objects/02-classes-and-interfaces/index.md) — the source-level class rules
- [Strong reference cycles in the language guide](../../language/04-values-and-objects/02-classes-and-interfaces/index.md)
