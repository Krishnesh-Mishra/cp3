---
title: "Workers and threads"
---
Use a [worker](/standard-library/25-concurrency/02-workers.md) for a long-lived
program with a separate event loop. Import `Worker` and `Thread` from
`std/concurrency`. Use [`WorkerPool` and `PoolThread`](/standard-library/25-concurrency/09-worker-pools.md)
for a queue of tasks sharing the same entry point.
