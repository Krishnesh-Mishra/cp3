---
title: "Parallel computation"
---
Use `parallel` for CPU work that can run while the event loop handles other requests.
The call submits work immediately. Awaiting the returned promise collects the result.
Use `syncParallel` when the caller can wait in place, for example in a batch program.

```ts
import { parallel, syncParallel } from "std/concurrency";
import console from "std/console";

const numbers = [2, 4, 6];
const pending = parallel.map(numbers, (value) => value * 2);
const [name, size] = syncParallel.run(() => "batch", () => 3);
const doubled = await pending;
console.log(name, size, doubled.join(","));
```

The map produces `[4, 8, 12]` in input order. The second computation can overlap
the first. Both APIs use the same native scheduler. Keep the callbacks synchronous.

## Choose a result shape

| Operation | Result after completion | Use it for |
| --- | --- | --- |
| [`run(f, g, ...)`](./run.md) | A tuple in argument order | Independent calculations with different return types |
| `map(input, (value, index) => ...)` | A new array | Transforming each input, optionally using its index |
| [`for(start..end, body)`](./for.md) | No value | Filling preallocated slots or updating each slot in place |
| [`reduce(start..end, initial, body)`](./reduce.md) | The final accumulator | Combining a range into one answer |

Each async call must be awaited on every path. To join several outstanding jobs
together even on failure, use `await Promise.allSettled([first, second])`.
`Promise.race` observes the first settlement. The remaining jobs keep running.
To migrate code that depended on blocking calls, import `syncParallel` explicitly
and change the receiver. For `run`, use tuple destructuring or a literal index.

## Keep input stable

A job borrows the data it uses. It may read the same array as another reader.
Wait for **all** readers before mutating the array, including through another name.
Keep captured bindings stable until you join the job. A `for` that writes a captured
array needs exclusive access. Each iteration can read or write its own slot. Reading
`out[0]` while other iterations update `out[i]` is unsafe. Reading `input[0]` from a
separate read-only array is fine. Appending and resizing change the whole container.

## Handle a write from another callback

```ts
import { parallel } from "std/concurrency";

const values = [3, 4];
const task = parallel.run(() => values[0], () => values[1]);
setTimeout(async () => {
    await parallel.whenIdle(values);
    values.push(5);
}, 0);
await task;
```

Use `if (parallel.isIdle(values))` to skip a busy array or `await parallel.whenIdle(values)`
to wait for it. Waiters are queued in request order. Check again after another `await`
or a call that can start a conflicting operation. A check is a snapshot. It does
not reserve the array. Keep the mutation next to the check. Where overlap depends on
runtime scheduling, a guarded mutation can throw `ParallelAccessError`. Catch it only
when your code can handle the conflict. Idle checks do not replace joining your tasks.

## Choose the amount of work

Scheduling and promise delivery have a cost. Measure the complete operation with
representative input sizes. Small ranges and nested kernels can run serially.
For an ongoing conversation with state, use a [worker](../02-workers.md).
For repeated jobs that reuse initialized state, use a [worker pool](../09-worker-pools.md).
