---
title: "Event loop and timers"
---

## Two-loop design

CP3's runtime `EventLoop` (`src/runtime/include/cp3/async/eventloop.hpp`) is the **only** scheduling authority, and there is exactly one per thread (`currentLoop()`). It owns timers, promise continuations, and the exit rule: **a program exits when there is no pending work** — an open server counts as pending work, which is why `app.listen(...)` keeps the process alive.

Libuv is deliberately **not** a peer. It is an external event source plugged into the loop through three opaque callbacks (`src/runtime/src/async/uv_loop.cpp`):

| Callback | What it does |
| --- | --- |
| `poll` | Runs `uv_run(&loop, UV_RUN_NOWAIT)` — one non-blocking turn |
| `waitTurn` | Arms a bridge timer bounded by the nearest runtime timer, runs `uv_run(&loop, UV_RUN_ONCE)` |
| `wake` | `uv_async_send` — the thread-safe nudge used by cross-thread posts |

If a program never imports anything network- or I/O-related, no libuv is initialized at all, and generated code never sees a `uv.h` type. uWebSockets rides the same libuv loop through `uWS::Loop` with a deliberately borrowed (never freed) handle. There is exactly one `uv_loop_init` in the tree — the per-thread loop is leaked for the life of the thread by design, because a program exits once the event loop has no pending work left.

## Cross-thread replies and external work

When exactly one task is ready, `runOnce()` and `pumpReadyTasks()` pop it before invoking it, saving a temporary deque. A nested pump sees the task already removed. Larger batches still drain in FIFO order from a detached queue. The ready-task pump drains microtasks after the callback and runs cycle collection, when enabled, after the batch.

The timed condition-variable wait wakes for incoming work, a stop request or the timer deadline. The untimed wait also accepts a zero external producer count. `retainExternal()` increments the count under the mutex without waking the loop. Posts signal incoming work, and `releaseExternal()` notifies waiters only when the count falls to zero.

## Standalone I/O waits

Descriptor waits and `waitUntil()` reuse the pending promise constructed with each waiter. A lone matching descriptor waiter moves directly out of the subscription. With multiple waiters, the poll callback moves matching handles into a ready list and keeps the rest subscribed.

The main-loop poster publishes its ready flag once, after installing the async handle and transferring pending callbacks to the queue. Later initialization checks read the flag with acquire ordering and skip the mutex. Posting still locks the queue. Failed initialization leaves the poster available for retry.

The two-argument `pollUntilDone(getSocket, checkProgress)` checks progress once before creating a coroutine. A buffered `POLL_DONE` result returns a fulfilled promise without reading the socket. Named numeric callbacks keep their result types for this check. A read or write wait continues from the observed state. Exceptions still reject the promise and `await` still resumes through the microtask queue.

In 10 alternating Windows x64 runs of one million already-ready polls with `await` per run, median time per poll fell from 233.57 to 40.52 ns with typed callbacks and from 174.77 to 38.81 ns with the default overload.

Source: `src/std/io/include/cp3/std/io.hpp`, `src/std/io/runtime.cpp` and `src/runtime/src/async/eventloop.cpp`.

## Timers and the heap

Runtime timers live in a binary min-heap ordered by `(deadline, insertion id)`, with a fast FIFO path for delay-zero timers. Repeating timers use libuv's fixed-schedule semantics (`deadline += period`, minimum 1 ms), and the timer phase drains due timers back-to-back. Await-able sleeps, microtasks, and `setImmediate` are scheduled on the same machinery.

## Queue and cancellation costs

| Implemented | Scope |
| --- | --- |
| Indexed timer cancellation | The timer heap builds a timer-ID index when repeated cancellation scans warrant it: a flat open-addressing table (backward-shift deletion, sized by live timers) replacing per-swap hash finds in a node-based map. The ordinary heap path remains available for small timer sets. `timer-density` fell from 786 ms to 579 ms, the fastest row in its table. |
| Listener snapshot reuse | `EventEmitter` reuses listeners between edits and preserves the current emission order when a callback changes registrations. Console's synchronous listener dispatch skips unused promises. |
| Timer and microtask rings | Ready timers drain through a ring structure and microtasks through a ring buffer, with branch hints on the hot paths, instead of repeated scans of growable queues. |

Source: `src/runtime/include/cp3/async/eventloop.hpp`, `src/runtime/src/async/eventloop.cpp` and `src/runtime/src/async/timers.cpp`.
