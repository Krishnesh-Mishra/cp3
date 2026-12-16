---
title: "Parallel work: threads, not just waiting"
---
## What this lesson covers

Async work and parallel work are easily confused because both make a program feel faster. They are different tools for different jobs. This subchapter draws the line honestly: `async` is about *waiting well* on one event loop; `parallel` is about *computing on several threads at once*.

## The words in plain language

- The **event loop** is the one scheduler per thread that runs your program: synchronous turns, microtasks, then due timers. `await` pauses the current function and lets the loop run other work.
- **Async** work is pausable waiting: `sleep`, network, and file operations whose answers arrive later. One event loop drives it all.
- **Parallel** work is synchronous computation spread across a pool of native threads, so CPU-bound steps can genuinely proceed at the same time.
- A **range** `start..end` is a half-open interval: `start` included, `end` excluded. The `parallel` functions iterate exactly these.

## Async waiting, parallel computing

| Question | Async (`await`, promises) | Parallel (`parallel.*`) |
| --- | --- | --- |
| What is being overlapped? | Waits -- the loop runs other work while one task is paused | Computation -- pool threads run synchronous closures simultaneously |
| Can the body `await`? | Yes -- that is the point | No -- closures are synchronous by contract (`CP3912`) |
| Shared stop machinery | Abort signals, deadlines, `Promise.race` | None of that applies inside a pool closure |
| Right tool when | The task is waiting on time, network, or files | The task is CPU work that can be split over a range |

Rule of thumb: if the bottleneck is *waiting*, stay async. If the bottleneck is *computing* and the work splits cleanly over a range, measure first, then reach for `parallel` -- and measure again before assuming a speedup.

## The lessons

1. [parallel.for, parallel.reduce, parallel.run](./01-parallel-for-reduce-and-run.md) -- the three ambient pool functions over half-open ranges, with the checker's capture-safety rules.
2. [Workers and threads, honestly](./02-workers-and-threads.md) -- the ambient `Worker`/`Thread` names, what the checker insists on at the boundary, and where the deep machinery lives.

## Where the deep machinery lives

This subchapter teaches the honest contract a working programmer needs -- signatures, shapes, and refusal rules. The full worker model, message shapes, termination rules, and pool behavior are in the [Concurrency](/standard-library/25-concurrency/) pages, and the [import-free constructors page](/language/99-global-builtins/04-import-free-constructors.md) is the reference for the ambient `Worker` and `Thread` names.

## Recap

- Async overlaps *waits* on one event loop; parallel overlaps *computation* across pool threads.
- Parallel closures are synchronous -- no `await` inside them -- and operate over half-open ranges.
- Learn the contract here, then read the concurrency pages before starting real workers.

Next lesson: [parallel.for, parallel.reduce, parallel.run](./01-parallel-for-reduce-and-run.md).
