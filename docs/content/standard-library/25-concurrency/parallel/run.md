---
title: "Independent tasks and ordered results"
---
Use `run` when the calculations have separate answers. Each zero-argument callback
contributes one position to the tuple, even when two positions have the same type.

```ts
import { parallel, syncParallel } from "std/concurrency";
import console from "std/console";

const numbers = [2, 4, 6];
const task = parallel.run(() => "ok", () => numbers[0], () => [3, 5]);
const [label, value, pair] = await task;
console.log(label, value, pair[1]);

const [first, second] = syncParallel.run(() => 1, () => 2);
console.log(first + second);
```

The first line prints `ok`, `2` and `5`. Position zero is a string and position
two is an array. Access by position follows declaration order, regardless of which
callback finishes first. Treat captured values as read-only. Use [`for`](./for.md)
for independent writes into preallocated storage.

## Inspect a failed group

```ts
import { parallel } from "std/concurrency";
import console from "std/console";

function failJob(): f64 {
    throw new Error("failure");
}

const failing = parallel.run(() => 10, () => failJob(), () => "done");
try {
    await failing;
} catch (error) {
    console.log(error.name);
    console.log(error.failedIndices[0]);
    console.log(error.results[0]);
    console.log(error.results[2]);
}
```

`run` waits for every callback. The example reports `ParallelError`, index `1`,
then `10` and `done`. A failed position in `results` is missing (`undefined`).
Use `failedIndices` to distinguish failure from a callback returning `undefined`.
The entries in `errors` correspond to those indices in argument order. The first
exception is also the cause. Completed side effects remain visible, including
effects performed before a throw. The blocking version throws at the call.

## Choose between a tuple and an array

When the number of inputs is known only at runtime, transform them with
[`map`](./index.md) or use [`reduce`](./reduce.md) for a single accumulator.
Use `run` for a fixed set of callbacks. The result has no array mutation methods.
