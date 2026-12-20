---
title: "Status checks with io.waitUntil"
---

## Definition

A **status check** asks whether an operation has already finished. Some libraries expose only a job identifier and a function to read its state. `io.waitUntil` calls your check immediately, then waits between checks until one returns `true`.

```c
int job_status(int job);
```

Suppose the SDK reports `0` while a job is running, `1` on completion and a negative code on failure. Here `job` is the identifier of a job already started by the application.

```ts
import io from "std/io";

await io.waitUntil({
  check: (): bool => {
    const code = sdk.job_status(job);
    if (code < 0) throw new Error("The job failed");
    return code === 1;
  },
  interval: 20,
  timeout: 5000
});
```

A check that returns `false` requests another attempt after 20 milliseconds. A thrown error ends the wait immediately and rejects the promise. Throw on a terminal failure so that a failed job does not continue to consume checks until the timeout.

## Choosing the interval

A short interval can detect completion quickly. It also increases the number of calls to the SDK during long jobs. For work of varying duration use an increasing interval.

```ts
await io.waitUntil({
  check: (): bool => sdk.is_finished(job),
  interval: { initial: 5, multiplier: 2, maximum: 80 },
  timeout: 30000
});
```

Here `is_finished` returns a boolean. After the immediate check, the requested delays are 5, 10, 20, 40 and then 80 milliseconds until the wait ends. With no `interval`, the fixed delay is 5 milliseconds. In an interval object, `initial` defaults to 5, `maximum` defaults to the initial value, and `multiplier` defaults to 1. The maximum is at least the initial value, and the multiplier is at least 1.

## Choosing a different wait

Each check runs on the event-loop thread. A call that waits for the job to finish belongs in [io.runBlocking](./02-run-blocking.md) or a [worker module](./06-worker-modules.md). For a socket with a nonblocking progress function, [io.pollUntilDone](./01-poll-until-done.md) can wait for readiness instead of asking periodically.

Use `onPoll` to observe each boolean result. On timeout or abort, stop the underlying job through its own API when required.

## Next step

[Readiness, deadlines and cancellation](./05-low-level-and-lifecycle.md) — Wait on one socket and follow an operation through its final event.
