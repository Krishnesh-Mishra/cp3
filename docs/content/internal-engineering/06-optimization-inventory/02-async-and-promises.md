---
title: Async non-blocking I/O
---
CP3 executes asynchronous work on **one event loop per thread**, without a hidden pool or an unobserved background thread. Asynchronous sequencing (`async`/`await`, promises, and timers) and multithreaded execution (workers and `parallel.*`) are distinct mechanisms governed by different rules; this page describes both the operation of the loop, the integration of libuv and uWebSockets with that loop, and the conditions required to keep the loop unblocked.

## Two-loop design

CP3's runtime `EventLoop` (`src/runtime/include/cp3/async/eventloop.hpp`) is the **only** scheduling authority, and there is exactly one per thread (`currentLoop()`). It owns timers, promise continuations, and the exit rule: **a program exits when there is no pending work** — an open server counts as pending work, which is why `app.listen(...)` keeps the process alive.

Libuv is deliberately **not** a peer. It is an external event source plugged into the loop through three opaque callbacks (`src/runtime/src/async/uv_loop.cpp`):

| Callback | What it does |
| --- | --- |
| `poll` | Runs `uv_run(&loop, UV_RUN_NOWAIT)` — one non-blocking turn |
| `waitTurn` | Arms a bridge timer bounded by the nearest runtime timer, runs `uv_run(&loop, UV_RUN_ONCE)` |
| `wake` | `uv_async_send` — the thread-safe nudge used by cross-thread posts |

If a program never imports anything network- or I/O-related, no libuv is initialized at all, and generated code never sees a `uv.h` type. uWebSockets rides the same libuv loop through `uWS::Loop` with a deliberately borrowed (never freed) handle. There is exactly one `uv_loop_init` in the tree — the per-thread loop is leaked for the life of the thread by design, because a program exits once the event loop has no pending work left.

## Coroutines and await semantics

Promise continuations enter the event loop's move-only `Task` directly.
Handler closures own their captures across scope exit. Captured bindings
that are reassigned share a cell with the enclosing scope.

`Promise.withResolvers()` uses Function2 for the copyable `resolve` and
`reject` callbacks. Each callback stores the shared promise-state handle
inline. A copied callback can still settle the same promise after the
resolver record goes out of scope. The first call to settle the promise wins.

`async` functions are lowered to **C++20 coroutines** with JavaScript's eager semantics: calling an async function starts it immediately. `await` always suspends to a queued microtask — never inline — and the continuation resumes after the loop drains the microtask queue, which is emptied completely and FIFO between macrotasks.

Promises are first-class: `Promise<T>` with `.then` / `.catchError` / `.finally`, combinators (`all`, `race`, `allSettled`, `any`), `Promise.withResolvers()`, and `for await` as the ordinary `for...of` shape with the bound value awaited (not an async-iterator protocol — it suspends the coroutine on each iteration). A rejected promise that nobody observes is **fatal at loop drain** (an unhandled-rejection abort, not a warning), which is deliberate: unreported background failures are more harmful than failures reported at loop drain.

## Timers and the heap

Runtime timers live in a binary min-heap ordered by `(deadline, insertion id)`, with a fast FIFO path for delay-zero timers. Repeating timers use libuv's fixed-schedule semantics (`deadline += period`, minimum 1 ms), and the timer phase drains due timers back-to-back. Await-able sleeps, microtasks, and `setImmediate` are scheduled on the same machinery.

## Suspension points for non-blocking calls

An `await` suspends the *current coroutine*; it does not move code to another thread and it does not make a blocking C call non-blocking. The async CP3 exposes:

- **`std/io`** — a libuv `uv_poll_t` reactor over a shared per-thread libuv loop: `waitReadable(fd)`, `waitWritable(fd)`, and `pollUntilDone(pollable)` suspend the calling coroutine while other work (timers, promise continuations, other fd waiters) keeps running. One 100 ms descriptor-validity check covers all pending waits; a descriptor closed while waiting rejects the promise.
- **`std/network` servers** — `createServer()` builds a uWebSockets `uWS::App` (or `SSLApp` for TLS) on the same loop; HTTP parsing and WebSocket framing happen inside uWS, in-process, in the same event loop. `createServer({ threads: n })` starts `n` OS threads, each with **its own loop and its own uWS app** (Windows: loop-0 listener plus a pre-open socket handoff; POSIX: `SO_REUSEPORT` listeners) — still one loop per thread, not one process and not a second scheduler.
- **HTTP fetch** — plain `http://` over its own libuv TCP pump; `https://` rides the same OpenSSL `TlsSocket` engine as everything else. Plain-HTTP connections are pooled per origin (a bounded idle cache; a stale pooled connection is retried transparently for idempotent methods); streaming uploads and requests carrying an explicit `Connection: close` bypass the pool so they are never resent on a reused connection. A response body is fully buffered before resolution.

A native call that blocks prevents its loop from progressing. Pure blocking libraries without a pollable descriptor are on the (not yet shipped) pool path, not the reactor path. CPU parallelism is provided by `parallel.*` and workers, not by `async`.

## Workers and `parallel.*`

**Workers** (`new Worker("./worker.cp3")` or an inline closure) run on a separate OS thread with its **own event loop**. The sides communicate only by typed messages through `Thread<In, Out>`:

- `postMessage(v)` deep-copies the payload into the receiving queue (numbers, strings, booleans, arrays, records, enums, unions); FIFO per sender; delivery queues until the receiver attaches a listener.
- `request(v)` resolves with the next `Out` message; `terminate()` is idempotent and drops queued messages and pending requests.
- The compiler rejects what it cannot transfer: wrong payload shapes, mismatched channel directions, and — for inline workers — any capture of an enclosing variable binding (CP3909). Top-level functions, imports, builtins, and types stay visible, because they are code, not state.

The numeric `parallel.*` kernels use **oneTBB**, supplied by a vendored static `libtbb.a` when a program needs it. The checker enforces rules about captures, accumulator types, and mutation. Return a reduction value when collecting a result. Worker and channel delivery use their own FIFO queues and drop queued work on close. See [Runtime libraries](../05-runtime-libraries.md).

## Runtime performance work

The base HTTP dispatcher skips mismatched methods before copying handlers. It compares plain literal route paths directly and scans parameter and wildcard paths as borrowed string segments. Captures are still owned by the request. Matched handlers are copied before callbacks run so route registration during dispatch cannot invalidate the active handler.

| Implemented | Scope |
| --- | --- |
| Indexed timer cancellation | The timer heap builds a timer-ID index when repeated cancellation scans warrant it: a flat open-addressing table (backward-shift deletion, sized by live timers) replacing per-swap hash finds in a node-based map. The ordinary heap path remains available for small timer sets. `timer-density` fell from 786 ms to 579 ms, the fastest row in its table. |
| Settled-path posting | Continuations registering on an already-settled promise (and the value/sleep awaiter posts) assign straight into the reserved microtask ring slot; settling a promise with no continuations skips the drain entirely. FIFO order is unchanged. |
| Typed resume entries | Await resumes can enter the microtask ring as typed coroutine-handle entries (sentinel ops table): moves are plain 32-byte memcpy steals with zero indirect calls, vs ~7 indirect calls per hop through inline-task takes. The entry kind is additive — ordinary tasks are unaffected. |
| Promise-state size | The shared promise state carries one inline continuation slot (144 B → 104 B): nearly every promise receives exactly one continuation, and the rarer 2-fan-out spills to the existing vector once. A whole-corpus census confirms only the shared-gate fan-out shape spills. |
| Fused then-step blocks | A `then`/`catch`/`finally` derivation allocates one block holding the destination state plus the step's source/handler storage (manual storage, destroyed at step end, not block free), halving allocations per link (2 → 1) with identical retention semantics; the continuation spill array is a raw pointer (8 B) instead of a vector (24 B). Gated to small, 8-aligned handler tuples; everything else keeps the closure path. |
| Worker delivery coalescing | Worker ports publish listener lists copy-on-write (no per-message listener-vector copy), post at most one drain task at a time however many messages burst, and size the fast-path ring to 64 slots. FIFO order preserved. |
| Child-process plumbing | Spawns run two reader threads per child (the exit wait folds into the stdout reader after EOF instead of a third waiter thread), chunk handlers take strings by const reference (by-value listeners copy exactly once at their boundary), and reader buffers are 64 KiB heap locals. |
| Frame-pool indexing | Coroutine frame-cache buckets are indexed by a size hash (open addressing over a 32-slot table) instead of a linear scan over up to 16 buckets; retention bounds and exact-size reuse are unchanged. |
| Listener snapshot reuse | `EventEmitter` reuses listeners between edits and preserves the current emission order when a callback changes registrations. Console's synchronous listener dispatch skips unused promises. |
| Inline promise resolvers | `Promise.withResolvers()` returns plain callable structs holding the promise-state handle — no type-erased dispatch: construction and copy are one shared-pointer copy each, and the call settles inline. (Stored into a function-typed binding they convert to `fu2::function` as any callable would.) Measured head-to-head on `actor-ping-pong`: ~5% median improvement. |
| Worker message queue | A Rigtorp SPSC ring handles the fast path. FIFO overflow storage keeps order when the ring fills. |
| HTTP and WebSocket copies | Eligible HTTP response chunks borrow the payload. Fetch reuses receive storage for response bodies. WebSocket sends borrow bytes and can mask directly into frames. |
| HTTP response compression | `compression()` links streaming encoders when used. Responses negotiate encoding with the client. |
| Bulk synchronous file reads | Large `fs.readFileSync` reads use bulk I/O. Async file work is a separate scheduling question. |
| Unhandled-rejection registry | Tracking rejected-but-unobserved promises and clearing them when a handler observes the rejection are O(1) operations keyed by the promise state itself, instead of rescanning a registry per settlement. `async-cancellation` fell from 2002 ms to 646 ms, the fastest row in its table. |
| Promise-state diet | The shared promise state packs its small fields beside `status`, keeps fulfilled results inline, and side-boxes the rejection reason: a `48`-byte `Thrown` is allocated only by a rejecting settlement, shrinking the state from 176 B to 144 B — most states in a long pending chain never reject. Continuations assign straight into their ring slot, removing one `Task` move per continuation. |
| Timer and microtask rings | Ready timers drain through a ring structure and microtasks through a ring buffer, with branch hints on the hot paths, instead of repeated scans of growable queues. |
| Fetch connection pooling | Plain-HTTP `fetch` reuses idle connections per origin from a bounded pool (64 idle per origin), retrying idempotent requests once on a stale pooled connection. Interleaved head-to-head runs place `http-client-concurrent` ahead of the JavaScript client on this host. |
| Accepted-socket `TCP_NODELAY` | Sockets accepted by the uWS server run with `TCP_NODELAY`, matching cp3's own socket paths. With Nagle on, a small header write followed by body chunks stalls behind the peer's delayed ACKs whenever the peer reads slowly; on `large-response` (1 MiB bodies) this was the difference between 479 req/s at 14.5 ms p95 and 1871 req/s at 1.3 ms p95. |

Open work includes broader async callback de-erasure and timer strategies for cancellation-heavy traffic. Benchmark new changes with asynchronous handlers as well as synchronous handlers when the change affects suspension or scheduling. [Runtime and network candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#candidate-optimization-backlog)

## Event-loop exclusions

- It never runs a background thread that was not requested.
- It never stops the world. The cycle collector's trial-deletion pass (see [No garbage collector](./03-ownership-and-garbage-collection.md)) runs *at safe points* in this loop, budgeted and resumable — it is not a hidden GC interlude.
- It never shares mutable state across threads for you. Cross-thread delivery goes through `postFromThread` (mutex + condition variable + libuv async wake) — the one sanctioned path — and ownership of everything else stays explicit.

## Practical rules

1. One heavy synchronous loop in an `async` function stalls that loop — timers, fetches, and server requests on it all wait. Move CPU work to `parallel.*` or a worker.
2. `await` marks a suspension point, not a thread hop. Two tasks interleave only at awaits.
3. Unhandled rejections are fatal at drain; catch what you can or deliberately let it propagate — silently dropping them is not possible.
4. State belongs to a thread by construction: initialize module state before the loop starts, and prefer message passing to shared references when a boundary exists (`isWorkerBoundary`/`isParallelBoundary` are the checks).

## Inspecting the runtime

- `src/runtime/include/cp3/async/eventloop.hpp` — the loop contract, microtasks, `Task`, the exit rule.
- `src/runtime/src/async/uv_loop.cpp` — libuv bootstrap, `poll`/`waitTurn`/`wake` wiring.
- `src/runtime/src/async/timers.cpp` — heap and FIFO timer phases.
- `src/runtime/include/cp3/async/promise.hpp` — the `Promise<T>` codegen contract.
- Runtime unit tests: `src/runtime/tests/io_test.cpp`, `promise_test.cpp`, `worker_test.cpp`, `parallel_test.cpp`.

## Related pages

- [Ownership and garbage collection](./03-ownership-and-garbage-collection.md) — lifetime across the loop boundary
- [Async and concurrency, in the language](../../language/99-global-builtins/index.md) — checked `parallel.*` signatures and diagnostics
- [I/O readiness (std/io)](/package-management/03-native-libraries/04-socket-readiness/) and [Network](../../standard-library/13-network/index.md) — the user-facing APIs
- [Runtime libraries](../05-runtime-libraries.md) — libuv, uWebSockets and the rest of the native substrate
