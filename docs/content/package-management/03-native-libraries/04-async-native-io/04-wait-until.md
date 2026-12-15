---
title: Wait for a status to change with io.waitUntil
---

Some libraries give you neither a socket to wait on nor a callback to register. They offer a status function — "is this job finished?" — and it is your problem to ask again later. CUDA-style `isFinished` checks are the typical shape. `io.waitUntil({ check, ... })` asks for you: it calls `check` on an interval until the check reports completion, a deadline passes, or a signal aborts the wait.

```ts
import io from "std/io";

// Illustrative pattern (a CUDA-style library); not a shipped integration.
await io.waitUntil({
  check: () => cuda.isFinished(job),
  interval: 50,
  timeout: 120000,
});
```

## Signature

```ts
import io from "std/io";

await io.waitUntil({
  check: () => cuda.isFinished(job),   // () => boolean; true means finished
  interval: 10,                        // optional: ms, or adaptive object below
  timeout: 120000,                     // optional, milliseconds
  signal: deadline,                    // optional AbortSignal
  onStart: () => { /* ... */ },        // optional; runs once when polling starts
  onPoll: () => { /* ... */ },         // optional; runs after every check
  onDone: () => { /* ... */ },
  onError: (error) => { /* ... */ },
  onTimeout: () => { /* ... */ },
  onAbort: () => { /* ... */ },
  onFinally: () => { /* ... */ },
});
```

| Field | Required | Meaning |
| --- | --- | --- |
| `check` | Yes | `() => boolean`. Takes one status step. The operation completes when `check` returns `true`. Must return quickly and must not block. |
| `interval` | No | How long to wait between checks, in milliseconds, or an adaptive object `{ initial, maximum, multiplier }`. See below. |
| `timeout` | No | Whole-operation deadline in milliseconds. On expiry: `onTimeout`, then rejection with `std/io: timed out after N ms`. |
| `signal` | No | An `AbortSignal`. Aborting stops the polling, fires `onAbort`, and rejects with `AbortError: <reason>`. A pre-aborted signal means `check` is never called. |
| `onStart` | No | Runs once, before the first check, when polling actually starts. Does not run for a pre-aborted signal. |
| `onPoll` | No | Runs after every `check` call, whether it returned `true` or `false`. |
| `onDone` | No | Terminal: a check returned `true`. The promise resolves. |
| `onError` | No | Terminal: `check` threw. Receives the thrown error. |
| `onTimeout` | No | Terminal: the deadline passed. |
| `onAbort` | No | Terminal: the signal aborted. |
| `onFinally` | No | Exactly once, after the terminal callback. |

There are no `onReading`/`onWriting` callbacks: waiting on a status has no socket directions. The shared contract — exactly one terminal event, then `onFinally` once — is defined in [Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md#the-shared-lifecycle-events).

## Fixed interval

With a number, checks repeat at that spacing. The first check happens when the wait starts; each later check waits one interval after the previous one. A short fixed interval notices completion quickly but asks often while a job runs for a long time:

```ts
await io.waitUntil({
  check: () => cuda.isFinished(job),
  interval: 10,
  timeout: 60000,
  onPoll: () => console.log("still running..."),
  onDone: () => console.log("finished"),
});
```

Choose the interval from the job's typical duration: checking every 10 ms during a two-minute job is 12,000 status calls for no benefit. While the wait runs, the event loop is free — timers and other promises proceed between checks.

## Adaptive interval

An object interval starts small and grows toward a cap:

```ts
await io.waitUntil({
  check: () => cuda.isFinished(job),
  interval: { initial: 1, maximum: 50, multiplier: 2 },
  timeout: 120000,
});
```

| Field | Meaning |
| --- | --- |
| `initial` | Delay before the second check, in milliseconds. |
| `multiplier` | Each subsequent delay is the previous one multiplied by this factor. |
| `maximum` | Cap in milliseconds. Once a delay reaches the cap, it stays there. |

Worked timeline for `{ initial: 1, maximum: 50, multiplier: 2 }`. Delays are 1, 2, 4, 8, 16, 32, then capped at 50:

| Check | Time (ms) | Delay before next check | Note |
| --- | --- | --- | --- |
| 1 | 0 | 1 | Immediate first check at start. |
| 2 | 1 | 2 | |
| 3 | 3 | 4 | |
| 4 | 7 | 8 | |
| 5 | 15 | 16 | |
| 6 | 31 | 32 | |
| 7 | 63 | 50 | Next delay would be 64; capped at 50. |
| 8 | 113 | 50 | Steady state: one check every 50 ms. |
| 9 | 163 | 50 | |

If the job actually finishes at 90 ms, the 50 ms rhythm notices at 113 ms — 23 ms late, after only 8 checks. A fixed 10 ms interval would notice at 90 ms exactly, at the cost of 10 checks in the same span and many more over a long job. Adaptive polling trades a little completion latency for far fewer status calls during long operations, which is exactly the long tail that fixed polling handles badly.

Use adaptive intervals for jobs whose duration varies widely or runs long, and fixed intervals when completion latency matters more than check count.

## When check throws

A throwing `check` is an `onError` failure: polling stops, `onError` receives the thrown error, `onFinally` runs, and the promise rejects with that error. There is no retry and no swallowing:

```ts
import console from "std/console";
import io from "std/io";

try {
  await io.waitUntil({
    check: () => cuda.isFinished(job),
    interval: { initial: 5, maximum: 100, multiplier: 2 },
    timeout: 300000,
    onError: (error) => console.log("status check failed: " + error.message),
  });
} catch (error) {
  console.log("wait failed: " + error.message);
}
```

If a status read can fail transiently (a handle that is momentarily unreadable), handle that inside `check` itself: catch the transient case there and return `false`, reserving throws for real failures. Errors thrown from `check` intentionally become the operation's outcome.

## Timeout and abort

`timeout` bounds the whole wait, including the gaps between checks; `signal` cancels polling the same way as in the other `std/io` APIs:

- **Pre-aborted signal:** `check` is never called; the promise rejects at once with `AbortError: <reason>` (`onAbort`, then `onFinally`).
- **Mid-wait abort:** the next scheduled check never happens; the wait settles as aborted promptly rather than at the next interval tick.
- **Timeout:** the wait settles with `std/io: timed out after N ms` and `onTimeout` even if the next check was moments away.

Signals compose as usual — `AbortSignal.timeout(ms)`, `AbortSignal.any([...])` — per the [network errors and timeouts chapter](/standard-library/13-network/01-fetch/05-errors-and-timeouts/). Note that settling the wait does not stop the native job: a CUDA-style job keeps running on the device unless your library offers a cancel call, which you would invoke from `onTimeout`/`onAbort` and then govern by the library's lifetime rules.

## Choosing between this and the other patterns

- **The library has a socket?** Prefer `io.pollUntilDone` (page 1): readiness waits are event-driven and wake exactly when the socket can progress, instead of trading wakeups against latency.
- **The library calls back?** Prefer `io.fromCallback` (page 3): completion arrives as an event, with no polling at all.
- **Only a status check exists?** `waitUntil` is the honest tool. Poll adaptively, bound the wait with `timeout` or a signal, and stop the moment the check says finished.

## Gotchas

- **Busy checking.** A tiny fixed interval on a long job wastes work and can contend with the library itself. Start adaptive; grow to a sensible cap.
- **A blocking `check`.** `check` runs on the event-loop thread between intervals. If the status call itself blocks, the loop stalls despite the interval — that is a blocking-library problem (page 2 or a [Worker](../05-blocking-libraries-and-workers.md)), not a polling problem.
- **No timeout on a wait that must end.** Without `timeout` or a signal, a job that never finishes is waited on forever. Say so deliberately when you omit both.
- **Throwing for transient states.** Let `check` return `false` for "not yet"; reserve throws for failures you want to surface as `onError`.
- **Assuming settlement stopped the job.** It stopped the asking. The native operation follows its own rules until you cancel it through the library.

## Next step

[Low-level readiness waits and lifecycle events](./05-low-level-and-lifecycle.md) — the underlying waits, the shared lifecycle contract, and the multi-socket recipe.
