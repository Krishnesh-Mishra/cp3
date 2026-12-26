---
title: "I/O readiness and completion"
---

`std/io` connects a native operation to a CP3 promise. Choose the call according to the information the native API provides while the operation is pending.

```ts
import io from "std/io";

async function waitForInput(fd: f64): Promise<undefined> {
  await io.waitReadable(fd, { timeout: 2000 });
}
```

## Descriptor readiness

| Call | Resolves when |
| --- | --- |
| `io.waitReadable(fd, options?)` | The descriptor can be read. |
| `io.waitWritable(fd, options?)` | The descriptor can be written. |
| `io.waitReadWrite(fd, options?)` | Either direction is ready. |

Each takes a numeric descriptor (`f64`) and returns `Promise<undefined>`. The caller owns the descriptor and performs the read or write. A readable socket may have reached end of stream. Check the result of the operation and wait again if the library reports that it would block.

## Operations with a progress function

`io.pollUntilDone(options)` returns `Promise<undefined>`. Supply `poll: () => f64` to advance the operation and `socket: () => f64` to retrieve its current descriptor. CP3 calls `poll` again after the requested readiness event. Read the result from the library once the promise resolves.

The default progress codes are `io.POLL_READING`, `io.POLL_WRITING`, `io.POLL_DONE` and `io.POLL_FAILED`. For this convention you can also call `io.pollUntilDone(getSocket, checkProgress)`.

Use `status` in the options form to describe a library's own codes. Each field accepts a number, an array of numbers or a predicate `(code: f64) => bool`.

| Field | Action |
| --- | --- |
| `reading`, `writing` | Wait for the corresponding direction. |
| `readWrite` | Resume on either event. |
| `done` | Resolve the promise. |
| `failed` | Reject the promise. |

`onPoll(code)` receives each progress code. `onReading()` and `onWriting()` observe readiness requests. `onDone(code)` receives the completion code.

## Status checks without a descriptor

`io.waitUntil(options)` returns `Promise<undefined>`. Its required `check: () => bool` runs immediately. A `true` result completes the wait. For `false`, `interval` sets the delay before another check.

```ts
import io from "std/io";

async function waitForJob(ready: () => bool): Promise<undefined> {
  await io.waitUntil({
    check: ready,
    interval: { initial: 5, multiplier: 2, maximum: 100 },
    timeout: 3000
  });
}
```

Here the first retry waits 5 ms. Subsequent delays double up to 100 ms. A numeric `interval` requests a fixed delay in milliseconds. `onPoll(result)` receives the boolean from each check.

## Callbacks and blocking calls

| Call | Result | Contract |
| --- | --- | --- |
| `io.fromCallback<T>(executor, options?)` | `Promise<T>` | The executor receives `resolve` and `reject`. The first completion settles the promise. Arrange to unregister any listener the library retains. |
| `io.runBlocking<T>(fn, options?)` | `Promise<T>` | Runs a self-contained function off the event loop. It takes no arguments, captures no local state and returns a numeric, boolean, string or enum value. `workers` accepts an `i32` or `f64` worker count. |

Both calls pass the result to `onDone(value)`. A job that needs access to persistent mutable state can run in a [worker](./concurrency.md).

## Timeouts and cancellation

The options forms accept `timeout` in milliseconds and an `AbortSignal` in `signal`. The optional lifecycle callbacks are `onStart()`, `onDone`, `onError(message)`, `onTimeout()`, `onAbort()` and `onFinally()`. Readiness and status waits call `onDone()` without an argument.

A timeout or abort ends the wait. Native work may still be running. Keep the underlying resources alive until the library confirms that it has finished using them. See [Asynchronous native I/O](/package-management/03-native-libraries/04-async-native-io/) for the corresponding cleanup sequences.
