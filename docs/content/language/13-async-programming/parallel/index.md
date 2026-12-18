---
title: Parallel Work
---
## What this subchapter covers

Async work and parallel work are easily confused because both make a program feel faster. They are different tools for different jobs: `async` is about *waiting well* on one event loop; `parallel` and workers are about *computing on several threads at once*. The threading facilities themselves live in the standard library, in the [Concurrency chapter](/standard-library/25-concurrency/); these two pointer lessons draw the line and hand off.

## The lessons

1. [parallel.for, parallel.reduce, and parallel.run](./01-parallel-for-reduce-and-run.md) — where the pool functions are taught now, and why they left this chapter.
2. [Workers and Threads](./02-workers-and-threads.md) — where workers are taught now: the Concurrency chapter's Workers page, plus the reference page.

## Recap

- Async overlaps *waits* on one event loop; parallel overlaps *computation* across pool threads.
- Parallel closures are synchronous — no `await` inside them — and operate over half-open ranges.
- Read the Concurrency chapter before starting real workers or pool work.

Next lesson: [parallel.for, parallel.reduce, and parallel.run](./01-parallel-for-reduce-and-run.md).
