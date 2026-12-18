---
title: parallel.for, parallel.reduce, and parallel.run
---
## Where this lesson lives now

`parallel.for`, `parallel.reduce`, and `parallel.run` are no longer taught in the Asynchronous programming chapter. They are not language builtins material: together with workers and `SharedResource`, they are CP3's standard-library threading facilities, collected under the `std/concurrency` door and taught in the standard library's Concurrency chapter, in its `parallel` subchapter (CPU-bound work, the bounded pool, capture safety, and when *not* to use it) — the Workers pages hand off to that subchapter from [Worker messages, lifecycle, and retention](/standard-library/25-concurrency/03-workers-lifecycle). The exact signatures and safety contract are on the [concurrency reference page](/api-reference/standard-library/concurrency).

Two access facts are worth stating here, because this is where readers of the old lesson land:

- The spellings work with no import at all, and an exact-name import (`import { parallel } from "std/concurrency"`) changes nothing; the compiler recognises the `parallel.for` / `parallel.reduce` / `parallel.run` spellings by exact name. Aliased imports (`parallel as p`) are **not** recognised.
- Nothing about the constructs themselves changed in the move -- same synchronous pool, same half-open ranges, same checker-enforced capture rules. Only their documentation home moved, so there is now exactly one place that teaches them.

Next lesson: [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads).
