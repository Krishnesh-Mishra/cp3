---
title: "Worker pools"
---
Use a `WorkerPool` to reuse setup across jobs of a single type. A worker runs
one job at a time. The owner keeps the pending queue and hands jobs to ready
workers. A worker may keep its own state between jobs.

## Define the task

Save this entry as `calculate.cp3`. Each instance owns a multiplier and a count.
`onTask` returns the answer for one call to `run`. The callback may be async.

```ts
import { PoolThread } from "std/concurrency";

interface Calculator {
    task: f64;
    result: f64;
    broadcast: f64;
    event: string;
    closeResult: f64;
}

export default (thread: PoolThread<Calculator>) => {
    let multiplier = 1;
    let count = 0;
    thread.on((value) => {
        multiplier = value;
    });
    thread.onTask(async (input) => {
        await sleep(1);
        count++;
        thread.emit("processed");
        return input * multiplier;
    });
    thread.onClose(() => count);
};
```

## Start and resize the pool

Create the pool in `pool.cp3` and export it. Importers on the same event loop
use the same pool and queue.

```ts
import { WorkerPool } from "std/concurrency";

export const pool = new WorkerPool("./calculate.cp3", {
    size: { min: 1, max: 2, idleTimeout: 30000, shrinkBy: 2 },
    strategy: "least-loaded",
    autoRestart: true
});
```

In `main.cp3`, import the pool and submit a job.

```ts
import { pool } from "./pool.cp3";
import console from "std/console";

console.log(pool.info.size);
pool.on("message", (event) => {
    console.log(event.data);
});
await pool.initialize();
pool.broadcast(3);
const value = await pool.run(14);
console.log(value);
await pool.whenIdle();
console.log(pool.info.completed);
await pool.warm(2);
console.log(pool.info.size);
await pool.resize({ min: 1, max: 2, shrinkBy: 1 });
const totals = await pool.close();
console.log(totals.length);
console.log(totals[0]);
console.log(totals[1]);
console.log(pool.info.state);
```

The pool starts empty. `initialize()` waits for the minimum number of workers.
The first `run` initializes the pool automatically if needed. Here, the first
worker receives the multiplier `3` before the job, emits `"processed"` and
returns `42`. An event can report progress without completing a task.

`broadcast` sends a message to the current workers. It is useful for a live
configuration update between jobs. Initialize before broadcasting. Later workers
start from the entry file's defaults. For a setting every job must see, include
it in the task. A worker can use `thread.id` to filter a message.

## Plan for a burst

- `size.min` defaults to 1. `size.max` defaults to the hardware thread count,
  with a minimum of 1. A minimum of zero permits a completely idle pool to empty.
- `await pool.warm(2)` starts workers up to the requested count. The idle
  policy still applies to the extra capacity.
- `await pool.resize({ max: 4, shrinkBy: 2 })` changes only the given fields.
  Workers finish current jobs before retiring.
- `idleTimeout` is in milliseconds and defaults to 30000. `shrinkBy` defaults
  to 1. With 16 idle workers, a minimum of 2 and a step of 2, the count drops
  to 14 after one idle interval, then 12 after the next. A step of 40 stops at 2.
- `strategy` defaults to `"least-loaded"`. Choose `"round-robin"` to rotate assignments.

## Observe and stop workers

`pool.info` reports `state`, `size`, `active`, `idle`, `starting`, `stopping`,
`pending`, `completed`, `failed`, `restarts`, `min` and `max`. Size counts
ready workers, including active ones. Pending counts jobs waiting for assignment.

Use `pool.on("message", ...)` for emitted data and `"error"`, `"exit"` and
`"restart"` for lifecycle events. Set `autoRestart: true` to replace failed
workers. Retrying a failed task is an application decision because side effects
may already have happened.

Await every `run`. `await pool.whenIdle()` waits for the queue and running jobs
to drain. `await pool.close()` finishes the work and collects the remaining
workers' `onClose` results. `terminate()` requests a forced stop. Choose a
[worker](./02-workers.md) for a conversation with a specific long-lived instance.
