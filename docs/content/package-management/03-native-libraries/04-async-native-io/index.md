---
title: Asynchronous native I/O with std/io
---

`std/io` integrates a native library whose operations do not finish in one direct call. The library owns the socket, the protocol, and the progress rules. `std/io` supplies the waiting: readiness waits, a step loop, timeouts, cancellation signals, lifecycle callbacks, and a way to move a blocking call off the event-loop thread. Your `async` function suspends at each wait while timers and other work keep running.

This sub-chapter replaces the former single page, *Wait for a native socket with std/io*. That material is preserved here: the descriptor and completion basics are in [pollUntilDone](./01-poll-until-done.md), and the low-level waits are in [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md). Existing code keeps working — see the migration note at the end of this page.

## Why native libraries need these patterns

CP3 code is asynchronous: an `async` function can pause at an `await` and resume later. Native libraries were written in other styles:

- **Step by step** — a call starts an operation, reports that it needs to read or write, and returns quickly. You wait for the socket, take another step, and repeat until the library reports completion.
- **Synchronous and blocking** — one call does the whole job and does not return until it is done. Letting it run on the event-loop thread stalls everything else.
- **Callback based** — the library starts work now and invokes your completion callback later, possibly from a native thread.
- **Status based** — there is no socket and no callback. You ask "are you finished yet?" until the answer changes.

Each of the first four pages covers one style. Pick the page that matches your library:

| Library style | API | Example libraries (patterns) |
| --- | --- | --- |
| Exposes a socket and a progress step | `io.pollUntilDone(...)` | PostgreSQL-style client libraries (libpq-style socket + progress calls) |
| One blocking call that returns a scalar or string | `io.runBlocking(fn, options?)` | SQLite-style queries, OpenCV-style image scoring |
| Starts work and calls back on completion | `io.fromCallback(executor, options?)` | Async job libraries with start/cancel functions |
| A status function that reports completion | `io.waitUntil({ check, ... })` | CUDA-style `isFinished` checks |

The examples for real libraries in this sub-chapter are **illustrative patterns**, not shipped, tested integrations. Binding names such as `pg.socket` and `pg.query_progress` show the shape a wrapper exposes; adapt them to the names in your installed binding.

## How the pieces fit together

```text
your async CP3 code
        |
        |  await io.pollUntilDone(...) / io.runBlocking(...) / ...
        v
   std/io runtime ---- waits on ----> libuv poller
        ^                                  |
        |                                IOCP (Windows) / epoll (Linux) / kqueue (BSD, macOS)
        |                                  |
native library <---- steps, descriptors, callbacks, status codes
```

- The **native library** owns the connection or job. It advances when you call its step, start, or check function, and it reports what it needs next.
- The **`std/io` runtime** drives the wait: it asks the library for its current descriptor or status, waits for readiness or a timer, and calls your step again. For `runBlocking`, it instead runs your capture-free closure on a worker thread.
- **libuv** reports socket readiness from the operating system — IOCP on Windows, `epoll` on Linux, `kqueue` on BSD systems and macOS. The wait is event-driven, not a periodic poll of the descriptor.
- The **OS** signals readiness; libuv turns that into a wakeup on CP3's event loop, and your awaiting function resumes.

One rule holds for every pattern: **keep the native object alive while its operation is pending.** A connection, job handle, or context that the operation still references must stay reachable until the wait settles and the library's own rules say it can be released. `onFinally` means "the wait terminated"; it does not mean "safe to free the native operation" (see [lifecycle events](./05-low-level-and-lifecycle.md)).

## Choosing an API

Work through these questions in order:

1. **Does the library give you a socket descriptor and a nonblocking step?** Use `io.pollUntilDone(...)` ([page 1](./01-poll-until-done.md)). If several sockets are active at once, or you need custom logic between steps, write the loop yourself with `io.waitReadable` / `io.waitWritable` / `io.waitReadWrite` ([page 5](./05-low-level-and-lifecycle.md)).
2. **Does one call block until the job is done and return a bool, integer, float, or string?** Use `io.runBlocking(...)` ([page 2](./02-run-blocking.md)). The function must be capture-free: no captured variables, arguments as literals.
3. **Does the library accept a completion callback?** Use `io.fromCallback(...)` ([page 3](./03-from-callback.md)) and settle the promise from the callback.
4. **Does it offer only a status check, with no socket and no callback?** Use `io.waitUntil(...)` ([page 4](./04-wait-until.md)) with a fixed or adaptive interval.

If none of these fits — the call needs a live handle, captured values, or a non-scalar result — use a file-based `Worker` instead ([Run blocking libraries on a worker](../05-blocking-libraries-and-workers.md)). That remains the general escape hatch; `io.runBlocking` covers the common scalar case without a worker file.

All four APIs share the same options vocabulary: `timeout`, `signal`, and optional lifecycle callbacks (`onStart`, `onPoll`, `onReading`, `onWriting`, `onDone`, `onError`, `onTimeout`, `onAbort`, `onFinally`). Page 5 gives the exact semantics. Signals work the same way as in the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts/): pass `signal` into the call and cancellation is real, unlike racing a timeout promise outside the call.

## Contents

1. [pollUntilDone: drive a socket operation to completion](./01-poll-until-done.md) — the complete socket-loop reference, including the legacy two-argument form, custom status mapping, timeouts, signals, and a full [PostgreSQL-style worked example](./01-poll-until-done.md#a-full-postgresql-style-example)
2. [Run blocking calls with io.runBlocking](./02-run-blocking.md) — ephemeral and pooled worker threads, the capture-free rule, and why timeout does not kill the native call
3. [Bridge callback libraries with io.fromCallback](./03-from-callback.md) — the executor pattern, exactly-once settlement, and native-thread callback marshalling
4. [Wait for a status to change with io.waitUntil](./04-wait-until.md) — fixed and adaptive polling intervals for status-only libraries
5. [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md) — `waitReadable`, `waitWritable`, `waitReadWrite`, the shared lifecycle table, signal composition, and the multi-socket recipe

## Migration note

The former socket-readiness page documented three calls. All three still work with the same meaning:

- `io.waitReadable(fd)` and `io.waitWritable(fd)` — unchanged; both now also accept an optional options object with `timeout`, `signal`, and lifecycle callbacks.
- `io.pollUntilDone(getSocket, checkProgress)` — the legacy two-argument form is unchanged. In this form your step function returns the already-translated constants `io.POLL_READING` (1), `io.POLL_WRITING` (2), `io.POLL_DONE` (0), and `io.POLL_FAILED` (-1).
- The constants `POLL_READING`, `POLL_WRITING`, `POLL_DONE`, and `POLL_FAILED` are unchanged.

The new object form of `pollUntilDone` adds options and lets the status mapping live with the call instead of inside your step function:

```ts
import io from "std/io";

// Illustrative binding names; see page 1 for the full reference.
await io.pollUntilDone({ socket: () => pg.socket(conn), poll: () => pg.query_progress(conn) });
```

Nothing in existing programs needs to change. Adopt the new options — `timeout`, `signal`, custom `status`, lifecycle callbacks — only where they help.

## Next step

[pollUntilDone: drive a socket operation to completion](./01-poll-until-done.md) — start there if your library exposes a socket.
