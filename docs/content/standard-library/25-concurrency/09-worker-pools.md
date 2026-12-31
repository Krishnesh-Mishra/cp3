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
it in the task. A worker can use `thread.id` to filter a message. Each worker
processes broadcasts between tasks in submission order. A broadcast does not
consume a job slot for scaling purposes. Sending an update by itself does not
increase the number of workers.

## Plan for a burst

- `size.min` defaults to 1. `size.max` defaults to the hardware thread count,
  with a minimum of 1. A minimum of zero permits a completely idle pool to empty.
- `await pool.warm(2)` waits for a total of two ready workers. A request above
  `size.max` rejects. The idle policy still applies to the extra capacity.
  Calling `initialize()` again reuses the workers that are already ready.
- `await pool.resize({ max: 4, shrinkBy: 2 })` changes only the given fields.
  Workers finish current jobs before retiring.
- `idleTimeout` is in milliseconds and defaults to 30000. `shrinkBy` defaults
  to 1. With 16 idle workers, a minimum of 2 and a step of 2, the count drops
  to 14 after one idle interval, then 12 after the next. A step of 40 stops at 2.
- `strategy` defaults to `"least-loaded"`, which chooses an idle worker with
  the fewest assignments. Choose `"round-robin"` to rotate through available
  worker IDs, skipping workers that are starting, busy or stopping.

Use integer worker counts, a positive maximum and a positive shrink step.
The compiler reports `CP3960` if both bounds are literal numbers and the minimum
exceeds the maximum. The runtime checks the whole policy again after combining
the supplied fields with the current settings.

## Observe and stop workers

`pool.info` reports `state`, `size`, `active`, `idle`, `starting`, `stopping`,
`pending`, `completed`, `failed`, `restarts`, `min` and `max`. Size counts
ready workers, including active ones. Pending counts jobs waiting for assignment.

Use `pool.on("message", ...)` for emitted data. Register lifecycle listeners
before initialization to see startup failures. For example, add this listener
alongside the message listener in `main.cp3`.

```ts
pool.on("restart", (event) => {
    console.log(event.id);
    console.log(event.reason);
    console.log(event.attempt);
    console.log(event.error.message);
});
```

| Event | When it runs | Fields |
| --- | --- | --- |
| `message` | A worker calls `thread.emit` | `id`, `data` |
| `error` | Worker failure or failure handling a broadcast | `id`, `reason`, `attempt`, `error` |
| `exit` | A worker has stopped | `id`, `code`, `reason`, `result` for a successful cleanup with a declared result |
| `restart` | A replacement worker has initialized successfully | `id`, `reason`, `attempt`, `error` |

An exception from a task rejects its own `run` promise. The worker stays
available. Retrying a failed task is an application decision because side effects
may already have happened.

Set `autoRestart: true` to allow up to three replacement attempts per worker ID
after a startup or runtime failure. The first replacement has attempt number 1.
The replacement starts with fresh state and its predecessor's ID. A failed
replacement produces another error and exit. If an entry keeps failing to
initialize, the pool stops launching extra workers, keeps healthy workers and
rejects requests for unavailable capacity. Create a new pool to retry startup
after fixing the underlying problem.

Await every `run`. `await pool.whenIdle()` waits for the queue and running jobs
to drain. `await pool.close()` finishes the work and collects the remaining
workers' `onClose` results in worker ID order. Workers that already retired
reported their cleanup results through `exit`. `terminate()` requests a forced
stop, rejects unfinished jobs and skips normal cleanup callbacks. Choose a
[worker](./02-workers.md) for a conversation with a specific long-lived instance.
