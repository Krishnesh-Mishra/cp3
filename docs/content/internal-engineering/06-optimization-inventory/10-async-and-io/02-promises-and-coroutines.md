---
title: "Promises and coroutines"
---

An async function begins eagerly, and awaiting a value or promise always queues a continuation. The runtime specializes how continuations are stored and dispatched.

| Implemented | Scope |
| --- | --- |
| Settled-path posting | Continuations registering on an already-settled promise (and the value/sleep awaiter posts) assign straight into the reserved microtask ring slot; settling a promise with no continuations skips the drain entirely. FIFO order is unchanged. |
| Typed resume entries | Await resumes can enter the microtask ring as typed coroutine-handle entries (sentinel ops table): moves are plain 32-byte memcpy steals with zero indirect calls, vs ~7 indirect calls per hop through inline-task takes. The entry kind is additive — ordinary tasks are unaffected. |
| Continuation storage | The first task stays inline. The list stores its tag beside the total count and the exponent of the spill capacity. Extra entries grow from two slots by doubling. The shift is checked before allocation, and growth preserves FIFO order. On x64 the list occupies 48 bytes, down from 56. |
| Fused then-step blocks | A `then`/`catch`/`finally` derivation allocates one block holding the destination state plus the step's source/handler storage (manual storage, destroyed at step end, not block free), halving allocations per link (2 → 1) with identical retention semantics; the continuation spill array is a raw pointer (8 B) instead of a vector (24 B). Gated to small, 8-aligned handler tuples; everything else keeps the closure path. |
| Frame-pool indexing | Coroutine frame-cache buckets are indexed by a size hash (open addressing over a 32-slot table) instead of a linear scan over up to 16 buckets; retention bounds and exact-size reuse are unchanged. |
| Inline promise resolvers | `Promise.withResolvers()` returns plain callable structs holding the promise-state handle — no type-erased dispatch: construction and copy are one shared-pointer copy each, and the call settles inline. (Stored into a function-typed binding they convert to `fu2::function` as any callable would.) Measured head-to-head on `actor-ping-pong`: ~5% median improvement. |
| Unhandled-rejection registry | Tracking rejected-but-unobserved promises and clearing them when a handler observes the rejection are O(1) operations keyed by the promise state itself, instead of rescanning a registry per settlement. `async-cancellation` fell from 2002 ms to 646 ms, the fastest row in its table. |
| Rejection ownership | All promise handles share one state. That state uniquely owns the rejection box, saving a second reference count. Settlement allocates the box before changing status, so allocation failure leaves the promise pending. Observers see the same error and the same lifetime. |

Frame reuse uses exact-size buckets with bounded retention. Over-aligned frames use their appropriate allocation path. The compiler's [declaration-sinking proof](../06-memory/03-lifetime-and-last-use.md) can shorten selected locals' lifetimes across suspension.

Source: `src/runtime/include/cp3/async/promise.hpp`, `promise_impl.hpp` and `src/runtime/src/async/eventloop.cpp`.
