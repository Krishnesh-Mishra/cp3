---
title: Workers and Threads
---
## Where this lesson lives now

Whole-program workers are no longer taught in the Asynchronous programming chapter. `Worker`/`Thread` -- the two entry shapes (file and inline), typed deep-copied messages, handle retention, and the supervisor/cluster pattern -- are taught in the standard library's [Concurrency chapter](/standard-library/25-concurrency/02-workers.md), after its [mental-model page](/standard-library/25-concurrency/01-mental-model.md), with signatures on the [concurrency reference page](/api-reference/standard-library/concurrency.md). Read those pages before starting a worker: the checker enforces the whole boundary contract (`CP3905`–`CP3916` -- entry shape, literal module path, payload copyability, no enclosing captures, no async entries), and the Concurrency chapter states each rule with worked examples.

If your work splits cleanly over a range, the previous lesson's pointer applies: `parallel.for`/`reduce`/`run` cover most pool work without ever touching a worker boundary -- see the handoff at the end of [Worker messages, lifecycle, and retention](/standard-library/25-concurrency/03-workers-lifecycle.md).

## The names are ambient

`Worker` (a value binding: `new Worker(...)` resolves) and `Thread` (the worker-thread handle type) are ambient names — no import is needed to write them, and the same constructs are also reachable by exact-name import (`import { Worker, Thread } from "std/concurrency"`); aliased imports are not recognised. A worker starts from a module path string or an inline annotated entry arrow, and the entry must be annotated (`(thread: Thread<f64, f64>) => { ... }` for the inline form).

Next lesson: [Concurrency](/standard-library/25-concurrency/).
