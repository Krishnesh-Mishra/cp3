---
title: "Running CPU work"
---
Import `parallel` for eager asynchronous CPU work or `syncParallel` to wait
in place. Both accept synchronous callbacks.

```ts
import { parallel } from "std/concurrency";
import console from "std/console";

const [label, count] = await parallel.run(() => "items", () => 3);
console.log(label, count);
```

The result is a tuple in callback order. See [parallel computation](/standard-library/25-concurrency/parallel/index.md)
for `map`, `for`, `reduce`, joining tasks, and protecting captured data.

Use a [worker](/standard-library/25-concurrency/02-workers.md) for a long-lived
program with a separate event loop. Import `Worker` and `Thread` from
`std/concurrency`. Use [`WorkerPool` and `PoolThread`](/standard-library/25-concurrency/09-worker-pools.md)
for a queue of tasks sharing the same entry point.
