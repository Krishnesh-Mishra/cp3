---
title: "Async execution, workers and I/O"
---

Runtime optimizations reduce continuation allocations, scheduling overhead, message copies and native I/O movement while preserving the event-loop contract.

## Contents

- [Event loop and timers](./01-event-loop-and-timers.md) — ready queues, timer cancellation and reactor integration
- [Promises and coroutines](./02-promises-and-coroutines.md) — state layout, continuation storage and frame reuse
- [Workers and parallel work](./03-workers-and-parallelism.md) — fresh ownership transfer, delivery and task partitioning
- [Network and file throughput](./04-network-and-files.md) — connection reuse, response borrowing and direct file reads
