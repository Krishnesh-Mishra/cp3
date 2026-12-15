---
title: Run blocking calls with io.runBlocking
---

Some native libraries offer neither a socket and a step function nor a completion callback: one call does the whole job and does not return until it is finished. SQLite-style queries and OpenCV-style image operations are typical examples. Calling such a function from the event-loop thread stalls timers, other promises, and every other pending wait until it returns.

`io.runBlocking(fn, options?)` runs a capture-free closure on a worker thread and returns a promise for its result. While the call runs, the event-loop thread stays free; when `fn` returns, the promise resolves with the value.

```ts
import io from "std/io";

// Illustrative binding names. The argument is a literal on purpose; see
// "The capture-free rule" below.
const score = await io.runBlocking(() => vision.score_file("photo.jpg"));
```

This page is the complete reference for `runBlocking`: workers semantics, the capture-free restriction, allowed result types, timeout and abort behaviour, lifecycle callbacks, and when to use a Worker file instead.

## Signature

```ts
import io from "std/io";

const result = await io.runBlocking(fn, {
  workers: 0,          // optional; see "workers: ephemeral vs pooled"
  timeout: 5000,       // optional, milliseconds
  signal: deadline,    // optional AbortSignal
  onStart: () => { /* ... */ },
  onDone: () => { /* ... */ },
  onError: (error) => { /* ... */ },
  onTimeout: () => { /* ... */ },
  onAbort: () => { /* ... */ },
  onFinally: () => { /* ... */ },
});
```

| Field | Required | Meaning |
| --- | --- | --- |
| `fn` | Yes | A capture-free closure returning a `bool`, integer, float, or string. Runs on a worker thread, not the event-loop thread. |
| `workers` | No | A maximum-concurrency bound, never an unbounded thread spawn. Omitted or `0`: ephemeral mode — one job runs at a time on a fresh thread (created for that job, deleted when it finishes); further concurrent calls queue FIFO. `N` (1, 2, 5, ...): a persistent pool of `N` threads pulling from the same FIFO queue; calls beyond `N` wait. See below. |
| `timeout` | No | Deadline in milliseconds, clocked from the call — it includes any time spent waiting in the queue. Expiry rejects with `std/io: timed out after N ms`; a still-queued job is removed and never runs, and a running native call itself is not killed. |
| `signal` | No | An `AbortSignal`. Aborting rejects the wait with `AbortError: <reason>`; a still-queued job is removed and never runs, and a running native call is not killed. A pre-aborted signal means `fn` never runs. |
| `onStart` | No | Runs once when execution actually begins on a worker thread. Does not run for a pre-aborted signal, nor for a queued job cancelled before it starts. |
| `onDone` | No | Terminal: `fn` returned a value and the promise resolves with it. |
| `onError` | No | Terminal: `fn` threw (including a native throw). Receives the error the promise rejects with. |
| `onTimeout` | No | Terminal: the `timeout` deadline passed. |
| `onAbort` | No | Terminal: the signal aborted. |
| `onFinally` | No | Runs exactly once after the terminal callback. Means "the wait terminated", **not** "the native call finished". See the warning below. |

There are no `onPoll`, `onReading`, or `onWriting` callbacks here: a blocking call has no steps to poll and no socket states. The shared lifecycle contract (exactly one terminal event, then `onFinally` once) is defined in [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md#the-shared-lifecycle-events).

## workers: ephemeral vs pooled

The `workers` option is a **maximum-concurrency bound** — never an unbounded thread spawn. In both modes, calls beyond capacity wait in a FIFO queue: the timeout clock starts at call time and includes that queue waiting, abort or timeout while queued removes the job so it never runs, and `onStart` fires only when execution actually begins on a worker (a queued job cancelled before starting never fires `onStart`). The bound matters for safety: each thread reserves stack memory, so spawning a fresh thread per call without a limit can exhaust the process; a bounded queue is the safe default.

| `workers` | Threading behaviour |
| --- | --- |
| Omitted, or `0` | **Ephemeral.** Exactly one job runs at a time. A fresh worker thread is created for that job and deleted when it finishes; the next queued job then gets a fresh thread. Concurrent calls beyond the running one wait in the queue (FIFO) — ephemeral mode never spawns a thread per concurrent call. No thread is held between calls. |
| `N` (1, 2, 5, ...) | **Persistent pool.** `N` worker threads are kept alive and reused across `runBlocking` calls that specify the same pool size, so thread startup cost is paid once instead of per call. The `N` threads pull jobs from the queue; calls beyond `N` wait in the queue rather than creating more threads. |

```ts
// Ephemeral (the default): one-off job, nothing held afterwards. Concurrent
// calls still run one at a time; the rest queue FIFO.
const count = await io.runBlocking(() => sqlite.count_rows("app.db", "readings"));

// Pooled: this application runs many image scores; keep 5 threads warm.
const score = await io.runBlocking(() => vision.score_file("photo.jpg"), { workers: 5 });
```

Choosing between them:

- **Ephemeral** suits occasional calls. Nothing is kept alive between jobs, and there is no pool to size. The cost is thread creation per job, and throughput is one job at a time: concurrent calls queue FIFO instead of running in parallel.
- **A pool** suits repeated calls. The `N` threads stay alive between jobs, so startup cost is amortised. Calls beyond the pool size wait in the FIFO queue for a free thread rather than creating more.
- **Pool size** is a concurrency budget: roughly, the number of blocking jobs you are willing to run at the same time. `5` is a large pool for a desktop tool; `1` means "serialise these jobs, but keep the thread warm" — the contended behaviour of ephemeral mode, without paying thread creation per job.

A pooled thread is reused, so any thread-local state the native library keeps (per-thread caches, initialised contexts) carries over to the next job the pool assigns to it. An ephemeral thread starts fresh every call. If your library's behaviour differs between a virgin thread and a reused one, pick the mode that matches its rules — or use a Worker file, which gives you full control of the thread's lifetime.

## The capture-free rule

`fn` must be a **capture-free closure**: it may not capture CP3 variables from the enclosing scope.

```ts
const path = "photo.jpg";

// Does not run: `path` is a captured variable.
const a = await io.runBlocking(() => vision.score_file(path));

// Runs: the argument is a literal inside the closure.
const b = await io.runBlocking(() => vision.score_file("photo.jpg"));
```

Why the restriction exists: `fn` executes on a different thread, and an arbitrary CP3 closure cannot safely run there. Captured variables reference heap values — strings being built, buffers, handles — whose ownership and lifetime belong to the event-loop thread. Copying a closure graph across threads would risk concurrent mutation, use-after-free, and torn reads. A capture-free closure has nothing to copy: it calls imported native functions with literal arguments and returns a scalar or string the runtime can hand back safely.

Consequences:

- **Arguments are literals.** Write paths, SQL text, constants, and flags directly in the closure body.
- **No handles.** A connection or job handle is a captured variable, so stateful objects cannot be passed this way. Open, use, and close inside a single call, or use a Worker file that owns the handle.
- **No computed inputs from the loop.** If a value is computed at runtime, it cannot be captured. Restructure so the value is a literal, split the job so each piece is literal-only, or use a Worker file, which receives computed values over its message channel.
- **No CP3 side effects inside `fn`** beyond the native calls themselves: there is no shared heap to mutate, and anything `fn` tries to use from the enclosing scope is a capture.

If your job needs captured values, live handles, or a non-scalar result, `runBlocking` is the wrong tool — see [When to use a Worker file instead](#when-to-use-a-worker-file-instead).

## Result types

`fn` must return one of:

| Result | Example |
| --- | --- |
| `bool` | `() => db.key_exists("app.db", "settings")` |
| integer | `() => sqlite.count_rows("app.db", "readings")` |
| float | `() => vision.score_file("photo.jpg")` |
| string | `() => db.read_setting("app.db", "theme")` |

The promise resolves with that value, converted to the corresponding CP3 type. Results outside this list — buffers, records, native handles, arrays — cannot cross back this way. Wrap the native call so the useful answer is a scalar or string (for example, have your adapter return a row count or a status string), or use a Worker file and send the result back over its channel.

## Timeout and abort: the wait ends, the call does not

Timeout and abort share one cancellation mechanism internally: both end the *wait*. Neither one kills the native call.

```ts
const score = await io.runBlocking(() => vision.score_file("photo.jpg"), {
  timeout: 2000,
  onTimeout: () => console.log("gave up waiting after 2 seconds"),
});
```

What actually happens on timeout or abort:

1. The promise rejects immediately — `std/io: timed out after N ms` for a timeout, `AbortError: <reason>` for an abort.
2. The terminal event (`onTimeout` or `onAbort`) fires, then `onFinally` once.
3. If the job is still queued waiting for worker capacity, it is **removed from the queue and never runs** — the rejection above is its only outcome, and `onStart` never fires for it. The timeout clock starts at call time, so queue waiting counts against the deadline.
4. If the job is already running, the native call keeps running on its worker thread until it returns on its own. Killing a thread in the middle of a native call is unsafe: the library may hold locks, half-written buffers, or inconsistent internal state, and forced termination can corrupt all of it.
5. When a running call eventually returns, its result is **discarded**. Nothing observes it: the promise is already settled, and an ephemeral thread then exits; a pooled thread returns to the pool for the next job.

> **Warning: `onFinally` does not mean "safe to free the native operation".**
>
> For `runBlocking`, `onFinally` means "the wait terminated". After a timeout or abort, the native call may still be running and still using whatever it was given. Do not delete files it is reading, close resources it owns, or reuse its scratch buffers until the library's own rules say the operation has quiesced — for example, until a Worker-file job reports completion, or a library cancel call has been honoured.

A pre-aborted signal is the limiting case of a queued cancellation: if the signal is already aborted when you call `runBlocking`, `fn` never runs at all. No thread starts the job, no native traffic happens, and the promise rejects at once with `AbortError: <reason>` (terminal event `onAbort`, then `onFinally`; `onStart` does not run). The same applies to a job cancelled while queued — `onStart` fires when execution actually begins on a worker, so a job removed from the queue before starting never fires it.

Signals compose exactly as in the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts/): `AbortSignal.timeout(ms)` as a self-pressing deadline, `AbortSignal.any([...])` to combine a deadline with a user cancel, and a fresh timeout signal created just before the call (its clock starts at creation). If both `timeout` and a signal are supplied, the earlier deadline wins.

## Errors from native throws

If `fn` throws — including a native call that throws (for example, a C++ exception surfacing through the binding) — the promise rejects with that error and `onError` fires as the terminal event:

```ts
import console from "std/console";
import io from "std/io";

try {
  const count = await io.runBlocking(() => sqlite.count_rows("app.db", "readings"), {
    onError: (error) => console.log("query failed fast: " + error.message),
  });
  console.log("count: " + count);
} catch (error) {
  console.log("rejected: " + error.message);
}
```

Errors the library reports through a status return value are not throws: check the returned code inside `fn` (or in your adapter) and either return it as the result or throw it yourself, so the promise outcome matches your intent.

## A worked example: pooling for a batch of scores

Suppose a tool renders a fixed set of report thumbnails with an OpenCV-style library (illustrative pattern; binding names are examples). The files are known literals, each score is independent, and the tool scores them often enough that thread startup is worth avoiding. A pool of five threads absorbs the work while the event loop stays responsive:

```ts
import console from "std/console";
import io from "std/io";

// Illustrative only: `vision` stands in for an installed image binding.
const reportPage = await io.runBlocking(() => vision.score_file("report.jpg"), { workers: 5 });
console.log("report.jpg: " + reportPage);

const coverPage = await io.runBlocking(() => vision.score_file("cover.jpg"), { workers: 5 });
console.log("cover.jpg: " + coverPage);
```

Both calls name the same pool size, so the second reuses threads the first one warmed. Note the boundary this example respects: every argument is a literal, because a loop variable would be a capture. A data-driven batch — paths computed at runtime — needs a [Worker file](../05-blocking-libraries-and-workers.md), which receives each path over its message channel. `runBlocking` is ideal for known literal jobs and one-off calls; the Worker file is the general mechanism.

## When to use a Worker file instead

Use the file-based `Worker` from [Run blocking libraries on a worker](../05-blocking-libraries-and-workers.md) when any of these is true:

- the job needs a computed input (a path built at runtime, a row read earlier);
- the job needs a live handle — an open connection used across several calls;
- the result is a buffer, record, array, or handle rather than a scalar or string;
- the job is a sequence of calls with CP3 logic in between, or replies to intermediate progress;
- you must be able to terminate the thread outright and join it, accepting that a blocking native call may have to return first.

In a Worker file the binding import and the blocking operation live in the worker module, inputs arrive over the typed message channel, and results are sent back the same way. `io.runBlocking` is the shortcut for the capture-free, scalar-result case; the Worker file is the general mechanism.

## Gotchas

- **Assuming timeout stops the work.** It stops the wait. The native call runs to completion in the background and its result is thrown away.
- **Freeing resources in `onFinally`.** See the warning above: after timeout or abort the call may still be using them.
- **Capturing by habit.** A closure that merely *reads* an outer variable is still a capture. Write the literal, or move the job to a Worker file.
- **Returning rich results.** Buffers and records cannot come back through `runBlocking`. Reduce the answer to a scalar/string in the adapter, or use a Worker.
- **Oversizing the pool.** Each pooled thread is held alive. Size the pool to the concurrency you actually want, not to the number of jobs in a batch.
- **Forgetting the event loop is free.** That is the point of the API: code after the `await` runs only when the job settles, but timers and other promises proceed meanwhile. Other `runBlocking` jobs proceed only up to the `workers` bound — ephemeral mode runs one job at a time, and calls beyond capacity wait in the FIFO queue (with their timeout clocks already running) rather than spawning a thread each.

## Next step

[Bridge callback libraries with io.fromCallback](./03-from-callback.md) — for libraries that start work now and call you back when it finishes.
