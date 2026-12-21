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

## Timers and the heap

Runtime timers live in a binary min-heap ordered by `(deadline, insertion id)`, with a fast FIFO path for delay-zero timers. Repeating timers use libuv's fixed-schedule semantics (`deadline += period`, minimum 1 ms), and the timer phase drains due timers back-to-back. Await-able sleeps, microtasks, and `setImmediate` are scheduled on the same machinery.

## Queue and cancellation costs

| Implemented | Scope |
| --- | --- |
| Indexed timer cancellation | The timer heap builds a timer-ID index when repeated cancellation scans warrant it: a flat open-addressing table (backward-shift deletion, sized by live timers) replacing per-swap hash finds in a node-based map. The ordinary heap path remains available for small timer sets. `timer-density` fell from 786 ms to 579 ms, the fastest row in its table. |
| Listener snapshot reuse | `EventEmitter` reuses listeners between edits and preserves the current emission order when a callback changes registrations. Console's synchronous listener dispatch skips unused promises. |
| Timer and microtask rings | Ready timers drain through a ring structure and microtasks through a ring buffer, with branch hints on the hot paths, instead of repeated scans of growable queues. |

Source: `src/runtime/include/cp3/async/eventloop.hpp`, `src/runtime/src/async/eventloop.cpp` and `src/runtime/src/async/timers.cpp`.
