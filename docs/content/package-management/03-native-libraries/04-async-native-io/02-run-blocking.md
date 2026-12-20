---
title: "Blocking calls with io.runBlocking"
---

## Definition

A **blocking call** occupies its thread until it returns. For example, a native function might read a complete file before reporting its size. `io.runBlocking` runs the supplied function on a worker thread and returns a promise for its result.

```c
int score_file(const char *path);
```

```ts
import io from "std/io";
import native "scoring" as sdk;

const score: i32 = await io.runBlocking((): i32 => {
  const value = sdk.score_file("first.dat");
  if (value < 0) throw new Error("Could not score first.dat");
  return value;
}, { timeout: 5000 });
```

The SDK in this example reports failure with a negative integer. The function checks that result and throws so the promise rejects. Without the check a negative number would still be a successfully returned value.

## What the worker can use

The function must be **capture-free**. It can call imported functions, use literal arguments and declare local variables. It cannot refer to an enclosing variable such as a file name received in a request.

```ts
const path = "first.dat";
const score = await io.runBlocking((): i32 => sdk.score_file(path)); // Capture error
```

The compiler applies the capture rule even when the variable is declared with `const`. Use a [worker module](./06-worker-modules.md) when each job receives a different path, needs a live connection or produces a record. `runBlocking` can return a copyable scalar such as `bool`, an integer, a floating-point value, an enum or a string.

## Running several jobs

```ts
const first = io.runBlocking((): i32 => sdk.score_file("a.dat"), { workers: 2 });
const second = io.runBlocking((): i32 => sdk.score_file("b.dat"), { workers: 2 });
const a: i32 = await first;
const b: i32 = await second;
```

Both calls are submitted before either result is awaited. Verify that the SDK permits concurrent use and allows these calls on background threads.

- Omitting `workers` or setting it to zero runs one job at a time on a fresh thread for each job. Negative values behave like zero.
- A positive `workers` value requests a persistent pool of that size. Use a consistent size across calls to the shared pool. A size of one reuses a thread while still executing one job at a time.

When all the workers are busy, further jobs wait in submission order.

## What a deadline covers

`timeout` counts milliseconds from submission, including the time in the queue. An `AbortSignal` passed as `signal` can end the wait earlier. A job cancelled while queued never runs. For a job already running, the wait rejects and CP3 discards a later result. The function can still finish its work, including changes to files or database records.

`onStart` reports the start of execution. `onDone` receives a successful result and `onError` receives an error message. See [timeouts and cancellation](./05-low-level-and-lifecycle.md) for the remaining callbacks and their order.

## Next step

[Completion with io.fromCallback](./03-from-callback.md) — Resolve a promise from an event and stop the listener safely.
