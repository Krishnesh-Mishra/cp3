---
title: "Async non-blocking I/O"
---

The runtime coordinates continuations, timers and native readiness on one event loop per thread.

## Two-loop design

One CP3 loop per thread owns scheduling. Libuv supplies socket and I/O readiness, and a suspended coroutine leaves the loop available to run other work. See [Event loop and timers](./10-async-and-io/01-event-loop-and-timers.md).

## Coroutines and await semantics

Suspension and settlement use compact continuation storage and queued resumption. See [Promises and coroutines](./10-async-and-io/02-promises-and-coroutines.md).

## Workers and parallel.*

Workers and explicit parallel kernels use dedicated scheduling mechanisms. See [Workers and parallel work](./10-async-and-io/03-workers-and-parallelism.md).

## Suspension points for non-blocking calls

Network and file APIs reduce native I/O and copy costs. See [Network and file throughput](./10-async-and-io/04-network-and-files.md).

## Timers and the heap

See [Event loop and timers](./10-async-and-io/01-event-loop-and-timers.md).

## Runtime performance work

See [Async execution, workers and I/O](./10-async-and-io/index.md).

## Event-loop exclusions

See [Event loop and timers](./10-async-and-io/01-event-loop-and-timers.md).

## Practical rules

See [Event loop and timers](./10-async-and-io/01-event-loop-and-timers.md).

## Inspecting the runtime

See [Verification and measurements](./12-verification-and-measurements.md).

## Related pages

See [Async execution, workers and I/O](./10-async-and-io/index.md).
