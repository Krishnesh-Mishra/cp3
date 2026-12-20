---
title: "Socket progress with io.pollUntilDone"
---

## Definition

A **nonblocking step** performs the work possible at the moment and returns a status. A **socket descriptor** identifies the connection the library wants to use next. `io.pollUntilDone` alternates between a step and a wait for the requested kind of socket readiness.

## A complete socket operation

```c
long long job_start(int total, int mode);
int job_socket(long long handle);
int job_poll(long long handle);
void job_close(long long handle);
```

This SDK returns a nonzero identifier for a new job. It reports `10` when the socket must become readable, `200` on completion and `-9` on failure. Its close function can also cancel an unfinished job.

```ts
import io from "std/io";
import native "jobs" as sdk;

const job = sdk.job_start(3, 0);
if (job === 0) throw new Error("Could not start job");
try {
  await io.pollUntilDone({
    socket: (): f64 => parseTo<f64>(sdk.job_socket(job)),
    poll: (): f64 => parseTo<f64>(sdk.job_poll(job)),
    status: { reading: 10, done: 200, failed: -9 },
    timeout: 5000
  });
} finally {
  sdk.job_close(job);
}
```

1. `poll` runs immediately. It takes one step and returns a code.
2. If the code is `10`, `socket` obtains the current descriptor. The library can replace the descriptor between steps, so read it again each time.
3. CP3 waits until the socket becomes readable. Other operations can run meanwhile.
4. CP3 calls `poll` again. A code of `200` completes the wait. A code of `-9` rejects it.

The timeout covers the entire sequence. Both `socket` and `poll` execute on the event-loop thread, so each must return promptly. The example uses `parseTo<f64>` because the SDK returns C integers and the wait accepts `f64` values.

## Status codes

| State | Default | Action |
| --- | --- | --- |
| `reading` | `1` | Wait until the socket is readable. |
| `writing` | `2` | Wait until the socket is writable. |
| `readWrite` | No default | Wait for either condition. |
| `done` | `0` | Complete the wait. |
| `failed` | `-1` | Reject the wait with the failed code. |

A `status` entry replaces the rule for that state. Omitted states keep their defaults. Each rule accepts a number, an array of numbers or a predicate. For example, this library has two success codes and treats all negative codes as failures.

```ts
await io.pollUntilDone({
  socket: (): f64 => parseTo<f64>(sdk.job_socket(job)),
  poll: (): f64 => parseTo<f64>(sdk.job_poll(job)),
  status: {
    reading: 10,
    writing: 11,
    readWrite: 12,
    done: [200, 201],
    failed: (code: f64): bool => code < 0
  }
});
```

Exactly one state must match each result. An unrecognized result produces an unknown-code error. A code matching several states produces an ambiguous-code error. Check defaults as well as explicit rules when resolving a conflict.

## A database query

A database adapter can expose a function to send a query, a nonblocking progress step and a function to collect rows. Suppose `send` returns zero on success and `progress` uses the default status codes.

```ts
if (pg.send(conn, "SELECT 1") !== 0) throw new Error("Query failed");
await io.pollUntilDone({
  socket: (): f64 => parseTo<f64>(pg.socket(conn)),
  poll: (): f64 => parseTo<f64>(pg.progress(conn)),
  timeout: 10000
});
const rows = pg.collect(conn);
```

These are example adapter names. Check the installed binding for the actual operations. The connection must stay open while the query is in progress. On timeout, follow the database library's cancellation or reset procedure before reusing the connection.

## Two-argument form

Existing code can also call `io.pollUntilDone(getSocket, checkProgress)`. In this form `checkProgress` must return `io.POLL_READING`, `io.POLL_WRITING`, `io.POLL_DONE` or `io.POLL_FAILED`. Their values are `1`, `2`, `0` and `-1` respectively. Use the object form for custom mappings, timeouts, cancellation and [lifecycle callbacks](./05-low-level-and-lifecycle.md#the-shared-lifecycle-events).

## Next step

[Blocking calls with io.runBlocking](./02-run-blocking.md) — Move a self-contained job off the event loop.
