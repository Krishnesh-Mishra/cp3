---
title: "Asynchronous native I/O"
---

## Definition

An **asynchronous operation** lets the program do other work while it waits for a result. A database client, for instance, can send a query, wait for the socket to become readable and collect the response later. While that function is waiting, the event loop can process timers and other requests.

Import `std/io` in the module that coordinates the operation.

```ts
import io from "std/io";
```

## Choosing a wait

Read the SDK's description of how the operation makes progress. The signature of a C function rarely tells you how long it takes.

| What the library provides | What the CP3 program does |
| --- | --- |
| A socket and a nonblocking progress function | Use `io.pollUntilDone` to alternate between a step and a readiness wait. |
| A single call that waits for the whole result | Use `io.runBlocking` for a self-contained scalar job or a worker module for messages and persistent state. |
| A callback that reports completion | Connect the callback to `io.fromCallback` and arrange to stop the listener. |
| A function that reports whether work has finished | Check its result periodically with `io.waitUntil`. |

When a call returns promptly, you can call the binding directly. Declaring the enclosing function `async` lets it suspend at a promise. A direct, blocking C function still occupies the calling thread until it returns.

## Who owns the operation?

The library owns its connection, socket or job according to the SDK contract. CP3 waits for progress or completion. If a wait expires, the library may still be reading from a file or writing to a buffer. Keep the resources available until the library's cancellation or completion procedure allows you to release them.

## Contents of this section

1. [Socket progress with io.pollUntilDone](./01-poll-until-done.md) — Wait between steps and interpret the library's status codes.
2. [Blocking calls with io.runBlocking](./02-run-blocking.md) — Move a self-contained job off the event loop.
3. [Completion with io.fromCallback](./03-from-callback.md) — Resolve a promise from an event and stop the listener safely.
4. [Status checks with io.waitUntil](./04-wait-until.md) — Poll for completion with a fixed or increasing interval.
5. [Readiness, deadlines and cancellation](./05-low-level-and-lifecycle.md) — Wait on one socket and follow an operation through its final event.
6. [Worker modules and message queues](./06-worker-modules.md) — Send a series of file names and receive a reply for each job.
