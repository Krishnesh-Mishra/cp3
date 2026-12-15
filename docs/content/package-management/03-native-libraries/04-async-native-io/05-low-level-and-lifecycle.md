---
title: Low-level readiness waits and lifecycle events
---

`io.pollUntilDone` drives the common socket loop for you, but sometimes you want the waits themselves: custom logic between steps, several sockets, or a lifecycle contract shared by every `std/io` API. This page is the reference for the three low-level waits — `waitReadable`, `waitWritable`, and `waitReadWrite` — and for the options, lifecycle events, error messages, and signal composition they share with the higher-level APIs.

## The three waits

```ts
import io from "std/io";

await io.waitReadable(fd);    // resolves when the socket becomes readable
await io.waitWritable(fd);    // resolves when the socket becomes writable
await io.waitReadWrite(fd);   // resolves when either happens first
```

Each call suspends only the awaiting function. On POSIX use the socket descriptor. On Windows use the socket value supplied by the library. The API takes an `f64`, so the descriptor must fit in its exact-integer range.

Readiness means the next step can try to make progress, even if a full reply has not arrived. Wait, take one step, and let the library say whether it needs more.

```ts
import io from "std/io";

async function advanceOnce(fd: f64): Promise<void> {
  await io.waitReadable(fd);
  // The socket is readable: take exactly one step now.
  stepOnce();
}
```

## Options object

All three waits accept the same optional second argument:

```ts
await io.waitReadable(fd, {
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
| `timeout` | No | Deadline in milliseconds for this wait. On expiry: `onTimeout`, then rejection with `std/io: timed out after N ms`. |
| `signal` | No | An `AbortSignal`. Aborting cancels the wait, fires `onAbort`, and rejects with `AbortError: <reason>`. A pre-aborted signal means the wait never starts. |
| `onStart` | No | Runs once when the wait actually starts. Does not run for a pre-aborted signal. |
| `onDone` | No | Terminal: readiness arrived (readable, writable, or either, per the wait used). The promise resolves. |
| `onError` | No | Terminal: the wait failed (invalid descriptor, closure or hangup while waiting, poll failure). Receives the error. |
| `onTimeout` | No | Terminal: the `timeout` deadline passed. |
| `onAbort` | No | Terminal: the signal aborted. |
| `onFinally` | No | Exactly once, after the terminal callback. |

The step-oriented callbacks — `onPoll`, `onReading`, `onWriting` — belong to `pollUntilDone` and `waitUntil`, where there are steps to report. A single readiness wait has no steps, so it exposes the terminal set above.

For the higher-level APIs, the full option sets are in their own pages: [pollUntilDone options](./01-poll-until-done.md#option-fields), [runBlocking options](./02-run-blocking.md#signature), [fromCallback options](./03-from-callback.md#lifecycle-callbacks), and [waitUntil options](./04-wait-until.md#signature).

## The shared lifecycle events

Every `std/io` waiting API — `pollUntilDone`, `runBlocking`, `fromCallback`, `waitUntil`, and the three waits on this page — speaks the same lifecycle vocabulary. All callbacks are optional; no event emitter is needed. The contract:

1. **`onStart`** runs once, before any work, when the operation actually starts.
2. **Progress callbacks** (`onPoll`, `onReading`, `onWriting`) run as the operation advances, where the API has steps or states to report.
3. **Exactly one terminal event** fires: `onDone`, `onError`, `onTimeout`, or `onAbort`.
4. **`onFinally`** runs exactly once after the terminal event, however the operation ended.

| Event | Fires when | Terminal? | Which APIs |
| --- | --- | --- | --- |
| `onStart` | The operation actually starts. Never runs for a pre-aborted signal. | No | All |
| `onPoll` | After each step or status check. | No | `pollUntilDone`, `waitUntil` |
| `onReading` | A step was classified as reading; the loop now waits for readability. Not fired for a `readWrite` wait. | No | `pollUntilDone` |
| `onWriting` | A step was classified as writing; the loop now waits for writability. Not fired for a `readWrite` wait. | No | `pollUntilDone` |
| `onDone` | The operation completed successfully. The promise resolves. | Yes | All |
| `onError` | The operation failed: a failed status, an unknown or ambiguous code, a throw, or a descriptor error. Receives the error. | Yes | All |
| `onTimeout` | The `timeout` deadline passed. | Yes | All |
| `onAbort` | The `signal` aborted. | Yes | All |
| `onFinally` | After the terminal event, exactly once. Means "the wait terminated". | No (follows terminal) | All |

Three consequences follow from the contract:

- **Exactly-once settlement.** Timeout, abort, completion, and failure race into a single outcome. Whichever terminal event fires first wins; nothing after it has any effect on the settled promise.
- **No resurrection.** After `onTimeout` or `onAbort`, no further progress callbacks fire for that call, even if the underlying native work later completes. Its result is discarded.
- **`onFinally` is not a cleanup guarantee for native state.** It means the wait terminated. After a timeout or abort, a `runBlocking` call or a callback job may still be running inside the library; after a `pollUntilDone` timeout, the connection may still be mid-request. Release native objects only under the library's own quiescence rules, as each API page explains.

### Pre-aborted signals

If the `signal` passed to any of these APIs is already aborted at call time, the operation never starts: no step, check, executor, or descriptor wait runs, no traffic is generated, and `onStart` does not fire. The promise rejects immediately with `AbortError: <reason>`, the terminal event is `onAbort`, and `onFinally` still runs exactly once. Check `signal.aborted` yourself if you also need to skip CP3-side setup.

### Error message formats

| Cause | Rejection |
| --- | --- |
| `timeout` elapsed | `std/io: timed out after N ms` (terminal `onTimeout`) |
| `signal` aborted | `AbortError: <reason>`, where `<reason>` is the reason passed to `abort(reason)` (terminal `onAbort`) |
| Native step, check, or closure threw | The thrown error, unchanged (terminal `onError`) |
| Invalid descriptor, closure while waiting, hangup, poll failure | A descriptor error naming the problem (terminal `onError`) |
| `pollUntilDone` unknown, ambiguous, or failed status code | `std/io: unknown poll status code <code>`; `std/io: ambiguous poll status code <code> matches multiple states`; `std/io: poll failed with code <code>` (terminal `onError`); see page 1 |

Timeout and abort share one cancellation mechanism internally: the wait is withdrawn and the promise settles once. They differ only in which terminal event fires and which message the rejection carries, so all of your code paths can treat them symmetrically.

## Combining signals

Signals are the same objects the network chapter uses — see [Errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts/) for the full treatment. The two compositions worth repeating here:

- **`AbortSignal.timeout(ms)`** — a signal that aborts itself after a duration. Its clock starts when you create it, so create it just before the call.
- **`AbortSignal.any([a, b, ...])`** — aborts when any ingredient aborts, carrying that ingredient's reason. The classic shape is a hard deadline *or* a user cancel, whichever comes first:

```ts
import { AbortController, AbortSignal } from "std/network";
import io from "std/io";

const controller = new AbortController();
const combined = AbortSignal.any([
  AbortSignal.timeout(30000),
  controller.signal,
]);

await io.pollUntilDone({
  socket: () => pg.socket(conn),
  poll: () => pg.query_progress(conn),
  signal: combined,
});
// Later, from anywhere: controller.abort("user gave up");
```

If you pass both `timeout` and a signal here, the earlier deadline wins. Passing a signal **into** an `io` call is what makes cancellation real; racing a timeout promise *outside* the call abandons your function but leaves the underlying wait pending (see page 1, [Timeouts, signals, and the race distinction](./01-poll-until-done.md#timeouts-signals-and-the-race-distinction)).

Callbacks passed to `io.pollUntilDone()` or `thread.on()` are invoked by the CP3 runtime on the event loop; native-thread completions delivered through `io.fromCallback` are likewise marshalled there (page 3).

## The multi-socket recipe

`pollUntilDone` drives one socket: its `socket` thunk names a single descriptor per iteration. Libraries in the libcurl style instead multiplex several transfers, each with its own socket, and the library reports the *set* of active sockets after every step. There is deliberately no multi-socket option on `pollUntilDone`; write the loop from the low-level waits:

```ts
import io from "std/io";

// Illustrative pattern modelled on a libcurl-style library; not a
// shipped integration. The library reports its active sockets and a
// progress step that returns the number still running.
async function driveTransfers(lib, sockets: () => f64[], step: () => number): Promise<void> {
  while (true) {
    // (Re)ask which sockets are active: the set changes between steps.
    for (const fd of sockets()) {
      await io.waitReadWrite(fd, { signal: lib.signal });
    }
    const running = step();
    if (running === 0) return;   // all transfers finished
  }
}
```

The shape is the same loop as `pollUntilDone`, with the socket set re-read each round:

1. Ask the library which sockets are active **now** — never cache the set across steps.
2. Wait for readiness on each. `waitReadWrite` suits transfers that may proceed in either direction; use `waitReadable`/`waitWritable` when your step distinguishes them.
3. Take one progress step for the whole library, then repeat until it reports nothing running.

Because the waits are sequential in this sketch, each socket is awaited in turn and the step runs as soon as the current wait returns. That is the honest manual-loop trade-off: full control over the socket set, in exchange for owning the scheduling. For the single-socket case, `pollUntilDone` does this bookkeeping for you and adds timeout, signal, and lifecycle handling.

## Performance notes

Design goals of the implementation (not measurements):

- **Event-driven readiness** via libuv — IOCP on Windows, `epoll` on Linux, `kqueue` on BSD systems and macOS — instead of periodic polling of descriptors.
- **No per-operation thread creation**, except `io.runBlocking` in ephemeral mode, where a fresh thread is created for the one running job and gone after it finishes; concurrent calls queue FIFO (ephemeral mode runs one job at a time — `workers` is a maximum-concurrency bound, never a thread spawn per call), and pooled mode reuses its threads instead.
- **Status mapping normalized once per operation**: `pollUntilDone` compiles its `status` option at startup rather than re-interpreting it on every step.
- **Optional callbacks cost nothing when absent.**
- **Race-safe, exactly-once settlement** across completion, failure, timeout, and abort.

## Gotchas

- **Waiting on a stale descriptor.** Re-ask the library for the current socket each round; descriptors change during connect and across transfers.
- **Treating readiness as completion.** Readiness means "try a step". The library may still report reading or writing afterwards.
- **Freeing in `onFinally`.** Termination of the wait is not proof the native operation quiesced. Follow the library's cancel/reset rules first.
- **Racing a timeout outside the call.** That abandons your function, not the wait. Pass `timeout` or `signal` into the `io` call.
- **Creating `AbortSignal.timeout(ms)` early.** Its clock starts at creation. Build it just before the operation.
- **Expecting `onPoll` before the first step.** `onPoll` reports steps already taken. `onStart` is the "operation began" signal.

## Next step

Back to the [sub-chapter overview](./index.md), or onward to [Run blocking libraries on a worker](../05-blocking-libraries-and-workers.md) for the general escape hatch when none of the four patterns fits.
