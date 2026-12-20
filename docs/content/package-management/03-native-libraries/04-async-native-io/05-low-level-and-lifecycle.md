---
title: "Readiness, deadlines and cancellation"
---

## Readiness

A socket is **ready** when the program can attempt a read or write. One read may produce only part of the response. Let the library determine whether another step is required.

```ts
import io from "std/io";

await io.waitReadable(fd);  // Wait for input.
await io.waitWritable(fd);  // Wait for output capacity.
await io.waitReadWrite(fd); // Wait for either condition.
```

These are three independent choices. Use the descriptor from the library on POSIX and the socket value provided by the library on Windows. The value must fit exactly in `f64`. Re-read the descriptor after each progress step if the library can replace the socket.

For multiple sockets, consult the SDK's active set after every step. A loop that awaits each socket in turn can stall on the first idle socket while another has data ready. Use the SDK's own multiplexing facility or an adapter when any of several sockets should wake the operation.

## Deadlines and signals

Each readiness wait accepts an optional second argument. A positive `timeout` sets a deadline in milliseconds. A `signal` provides a way to withdraw the wait.

```ts
const controller = new AbortController();
setTimeout((): undefined => {
  controller.abort("Request cancelled");
  return undefined;
}, 100);

try {
  await io.waitReadable(fd, { timeout: 5000, signal: controller.signal });
} catch (error) {
  console.log(error.message);
}
```

Whichever happens first determines the result. If the socket becomes readable within 100 milliseconds, this wait can complete before the abort. A later abort has no effect on the completed wait.

`AbortSignal.timeout(ms)` starts counting at creation. `AbortSignal.any([first, second])` lets either signal end the wait. Create a deadline signal when the time budget begins. Pass it directly to the I/O operation so CP3 can withdraw the underlying wait. Racing an unrelated timer promise against the operation leaves that wait active. See [network errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts/).

## The shared lifecycle events

The object forms of the waiting APIs share the following optional callbacks.

| Callback | When it runs |
| --- | --- |
| `onStart()` | The operation begins. In `runBlocking` this is the start of execution after any queue wait. |
| `onPoll(result)` | Each progress code from `pollUntilDone` or boolean from `waitUntil`. |
| `onReading()`, `onWriting()` | The corresponding single-direction wait in `pollUntilDone`. Neither runs for `readWrite`. |
| `onDone(...)` | Completion. Receives the final code for `pollUntilDone`, the value for `fromCallback` or `runBlocking`, and no arguments for status or readiness waits. |
| `onError(message)` | Failure, with the error message. |
| `onTimeout()` | The deadline expires. |
| `onAbort()` | The signal aborts the wait. |
| `onFinally()` | Once, following the event that ends the wait. |

One of `onDone`, `onError`, `onTimeout` and `onAbort` describes the outcome. `onFinally` follows that event even for a pre-aborted signal. A pre-aborted signal prevents `onStart` and the work itself.

## Reading a failure

A timeout rejects with `std/io: timed out after N ms`. An explicit abort reports `AbortError: <reason>`. An invalid socket or a failed readiness wait reports a descriptor error. A step that throws rejects with its error. For a poll code, check whether it matched zero, one or several [status rules](./01-poll-until-done.md#status-codes).

Use `onFinally` to finish reporting on the wait. Before releasing native resources, check the SDK's completion requirements. A job that was already running when the wait ended can still be using them.

## Next step

[Worker modules and message queues](./06-worker-modules.md) — Send a series of file names and receive a reply for each job.
