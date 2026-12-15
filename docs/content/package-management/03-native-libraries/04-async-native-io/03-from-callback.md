---
title: Bridge callback libraries with io.fromCallback
---

Many native libraries are asynchronous in their own terms: a start function registers your completion callback, returns immediately, and the library invokes the callback later when the job finishes — possibly from one of its own threads. `io.fromCallback(executor, options?)` bridges that style into a promise: your executor receives `resolve` and `reject` functions, wires them to the library's callbacks, and `await` resumes when the first of them fires.

```ts
import io from "std/io";

// Illustrative shape; see the worked example below for a complete version.
const result = await io.fromCallback((resolve, reject) => {
  lib.start(
    (value) => resolve(value),
    (message) => reject(message)
  );
});
```

## The executor pattern

`io.fromCallback` calls your executor **once, synchronously, when the operation starts**. The executor's job is to start the native work and connect the library's completion paths to `resolve` and `reject`:

```ts
io.fromCallback((resolve, reject) => {
  const job = lib.start_job({
    onComplete: (value) => resolve(value),
    onFailure: (message) => reject(message),
  });
  // Keep `job` reachable (see "Lifetime" below) for as long as the
  // library may still call back.
});
```

Rules of the pattern:

- **Start the work inside the executor.** Whatever registers callbacks or kicks off the native operation belongs there, so starting, timing, and cancellation all belong to this one call.
- **`resolve(value)` completes the promise** with `value` as the `await` result. Pass exactly the value your wrapper wants to deliver — the completion callback's payload, transformed if needed.
- **`reject(error)` fails the promise** with `error`. The `await` throws it into `try`/`catch`, and `onError` fires as the terminal event.
- **First settle wins, exactly once.** Whichever of `resolve`/`reject` is called first settles the promise; every later call is ignored. A library that reports completion and then an error (or a timeout that races a late completion) cannot settle the promise twice.
- **An executor that throws** rejects the promise with the thrown error (`onError`). This covers setup failures — bad arguments the binding rejects, a null job handle — before any native work starts.

## Thread marshalling: callbacks from native threads are safe

A callback library may invoke your completion handler on one of its own background threads. You do not marshal it yourself: `std/io` delivers native-thread callbacks onto CP3's event loop, so `resolve` and `reject` — and therefore the continuations that follow them — always run on the CP3 thread that is awaiting. There is no manual dispatch step and no lock to take in the callback.

This is the same safety story as the `@cp3 queued_callback` annotation described in [Adapt pointers, handles, and callbacks](../03-adapt-native-apis.md#understand-which-side-calls-a-callback), with one difference in who drives it:

- With a raw `queued_callback` subscription, *you* call `subscription.dispatch()` on the registering thread to run queued listeners, and `close()` to unregister.
- With `io.fromCallback`, the runtime performs that delivery for you: the completion callback you wire to `resolve`/`reject` is invoked on the event loop, and settlement happens there. If the library retains the callback or calls it from another thread, annotate the binding declaration with `@cp3 queued_callback` (naming the library's unregister function) so the binding enqueues invocations instead of calling into CP3 cross-thread; `fromCallback` then consumes the dispatched invocation.

Use `@cp3 synchronous_callback` only when the library contract promises the callback runs on the calling thread before the start function returns — never for a retained or foreign-thread callback. A library that needs a synchronous decision from a foreign thread needs a native adapter, as that page notes.

## Timeout, abort, and telling the library to cancel

```ts
const result = await io.fromCallback(executor, {
  timeout: 10000,
  signal: deadline,
  onAbort: () => jobs.cancel(currentJob),
});
```

- **`timeout`** bounds the wait in milliseconds. On expiry the promise rejects with `std/io: timed out after N ms` and `onTimeout` fires. The library's job is not automatically stopped — native code cannot be rewound — so if the library has a cancel function, call it from `onTimeout` as well.
- **`signal`** accepts an `AbortSignal` (see the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts/)). Aborting rejects with `AbortError: <reason>` and fires `onAbort`.
- **`onAbort` is your cancel hook.** It runs on the CP3 thread when the wait is aborted — and when a timeout ends the wait, use `onTimeout` for the same purpose. Calling the library's cancel function from the hook is the standard way to stop the native job instead of merely abandoning the promise.
- **Pre-aborted signal.** If the signal is already aborted at the call, the executor never runs: the library is never started, and the promise rejects immediately with `AbortError: <reason>`. Check `signal.aborted` yourself if you also need to skip CP3-side setup.
- **Late callbacks are ignored.** If the library completes after a timeout or abort already settled the promise, its `resolve`/`reject` calls are no-ops. The native job may still be finishing internally; see Lifetime below.

Timeout and abort share one cancellation mechanism internally; the difference is the terminal event (`onTimeout` vs `onAbort`) and the rejection message.

## Lifecycle callbacks

`io.fromCallback` accepts the shared lifecycle options. The ones that apply here:

| Callback | When it runs |
| --- | --- |
| `onStart` | Once, when the executor has run and the operation has started. Does not run for a pre-aborted signal. |
| `onDone` | Terminal: a completion callback resolved the promise. |
| `onError` | Terminal: a failure callback rejected the promise, or the executor threw. Receives the error. |
| `onTimeout` | Terminal: the `timeout` deadline passed. |
| `onAbort` | Terminal: the signal aborted. Use it to call the library's cancel function. |
| `onFinally` | Exactly once, after the terminal callback. Means "the wait terminated", not "the native job is gone". |

There is no `onPoll`/`onReading`/`onWriting`: a callback operation has no steps. The full contract — exactly one terminal event, then `onFinally` once — is in [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md#the-shared-lifecycle-events).

## A worked example with a fake async C library

The library below is invented — call it the fictional `jobs` library — and the code is an illustrative pattern, not a tested integration:

```c
/* Illustrative only: a fictional async job library. */
typedef void (*job_done)(int result, void *context);
typedef void (*job_fail)(const char *message, void *context);

int  job_start(const char *name, job_done done, job_fail fail, void *context);
void job_cancel(int job_id);
```

`job_start` registers the callbacks, starts work on the library's own thread, and returns a nonzero job id. The completion callback may run on that thread.

```ts
import console from "std/console";
import io from "std/io";
import native "jobs" as jobs;

// Illustrative binding surface for the fictional library above.
async function runJob(name: string): Promise<number> {
  return io.fromCallback((resolve, reject) => {
    const id = jobs.job_start(
      name,
      (result: i32) => resolve(result),
      (message: string) => reject(message)
    );
    if (id === 0) {
      reject("jobs: could not start job " + name);
    }
  }, {
    timeout: 30000,
    onTimeout: () => console.log("job timed out; cancel it in your wrapper"),
    onFinally: () => console.log("job wait settled"),
  });
}

try {
  const result = await runJob("nightly-report");
  console.log("result: " + result);
} catch (error) {
  console.log("job failed: " + error.message);
}
```

Adding real cancellation uses the `onAbort` hook. The hook runs on the CP3 thread, so it can reach state the executor recorded. Unlike `io.runBlocking`, the executor here runs on the CP3 thread, so capturing a job handle variable is fine:

```ts
async function runCancellableJob(name: string, signal): Promise<number> {
  let jobId: i32 = 0;
  return io.fromCallback((resolve, reject) => {
    jobId = jobs.job_start(
      name,
      (result: i32) => resolve(result),
      (message: string) => reject(message)
    );
    if (jobId === 0) {
      reject("jobs: could not start job " + name);
    }
  }, {
    signal,
    onAbort: () => {
      // Tell the library to stop the job. The promise rejects with
      // AbortError; a late completion callback, if the library sends
      // one anyway, is ignored.
      if (jobId !== 0) {
        jobs.job_cancel(jobId);
      }
    },
  });
}
```

The ordering is safe: the executor runs synchronously during the `fromCallback` call, so `jobId` is filled in before the call returns; an abort can only be delivered afterwards, on the event loop, when the hook reads it.

## Lifetime: keep the job reachable until it settles

The executor's closures are retained while the promise is pending, but the **native job** is yours to keep alive:

- Keep the job handle or context reachable until the promise settles *and* the library's rules are satisfied. If a timeout or abort ends the wait while the library is still working, the job object must outlive that work — otherwise a late callback writes into freed context.
- If you cancel through `onAbort`/`onTimeout`, still follow the library's rule for when the context may be released: often "when the cancel call returns", sometimes "when the terminal callback arrives". A late terminal callback after cancellation is ignored *by the promise*; it may still be the library's signal that the context is now safe to drop.
- Unregister retained callbacks (the `queued_callback` unregister function) once the operation is truly over, per the binding contract in [Adapt pointers, handles, and callbacks](../03-adapt-native-apis.md#understand-which-side-calls-a-callback).

## Gotchas

- **Resolving twice and expecting an error.** First settle wins; later calls are silently ignored. If that surprises you, the bug is in the wrapper wiring two paths to one outcome.
- **Forgetting the cancel hook.** Without `onAbort` (or `onTimeout`) calling the library's cancel function, abandoning the promise leaves the native job running to completion for nobody.
- **Freeing context in `onFinally`.** `onFinally` means the wait terminated. With a still-running native job, freeing its context can crash the late callback. Release context on the library's terms.
- **Doing CP3 work in the native callback.** Marshal through `resolve`/`reject` and let the settlement continuation do CP3 work on the event loop; do not touch shared CP3 state directly from a foreign-thread callback.
- **Assuming timeout kills the job.** It abandons the wait, exactly as with `io.runBlocking`. Cancellation is cooperative and goes through the library.

## Next step

[Wait for a status to change with io.waitUntil](./04-wait-until.md) — for libraries with neither a socket nor a callback, only a status check.
