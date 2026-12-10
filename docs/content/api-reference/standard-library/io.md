---
title: I/O readiness
---
`std/io` exposes reactor primitives for working with an existing socket descriptor: an async function suspends until the descriptor is readable or writable, while other waiters and timers continue.

It does not make a blocking native call concurrent: a call with no pollable descriptor cannot be made non-blocking by this module. Import it as a default import:

```ts
import io from "std/io";
```

`std/io` and [`std/network`](./network.md) share one libuv-backed event loop per thread. The full treatment is in the [io guide](/standard-library/18-io); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `waitReadable` | `waitReadable(fd: number): Promise<void>` | A socket descriptor number | `Promise<void>` | Resolves when that descriptor can be read from. Only the awaiting function pauses — other waiters and timers keep running. |
| `waitWritable` | `waitWritable(fd: number): Promise<void>` | A socket descriptor number | `Promise<void>` | Same pause, but for "ready to write". |
| `pollUntilDone` | `pollUntilDone(getSocket: () => number, checkProgress: () => number): Promise<void>` | A function returning the current socket descriptor, and one reporting progress | `Promise<void>` | A ready-made loop for hand-shaking native code: it calls `checkProgress`, waits as the returned `POLL_*` constant advises, and re-asks `getSocket` every round (descriptors can change mid-connect). An unknown progress answer rejects the promise. |
| `POLL_READING` | `POLL_READING: number` | — | `number` (`1`) | Progress answer meaning "not done — wait until readable". |
| `POLL_WRITING` | `POLL_WRITING: number` | — | `number` (`2`) | Progress answer meaning "not done — wait until writable". |
| `POLL_DONE` | `POLL_DONE: number` | — | `number` (`0`) | Progress answer meaning "finished" — the promise resolves. |
| `POLL_FAILED` | `POLL_FAILED: number` | — | `number` (`-1`) | Progress answer meaning "failed" — the promise rejects. |

## Contract

- `fd` is a native socket descriptor: an `int` on POSIX systems, or the `SOCKET` value on Windows. Keep it inside the exact-integer range of a `number`.
- A wait suspends only the calling async function. Many waiters can share one descriptor (for example one reader and one writer).
- The promise rejects when polling reports an error, the peer hangs up, the descriptor is invalid, or the descriptor is closed while the wait is registered (the runtime re-checks descriptors that have waiters and rejects with `std/io: fd closed while waiting`). There is no cancellation token: a pending wait stays pending until it settles or fails.
- The `POLL_*` constants are plain numbers because `checkProgress` returns numbers — compare against the constants themselves.
- Nothing here wraps arbitrary blocking calls: only descriptor-based waits suspend.

Behavior details: [io guide](/standard-library/18-io)
