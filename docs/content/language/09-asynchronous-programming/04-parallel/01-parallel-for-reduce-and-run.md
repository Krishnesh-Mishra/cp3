---
title: parallel.for, parallel.reduce, parallel.run
---
## What this lesson covers

Three ambient functions -- no import -- that run synchronous closures on a pool of native threads: `parallel.for` to visit a range, `parallel.reduce` to fold a range into one value, and `parallel.run` to execute a handful of independent closures and collect their results.

## The words in plain language

- A **range** `start..end` is half-open: `start` included, `end` excluded. `0..3` yields `0`, `1`, `2` -- never `3`.
- A **reduction** folds every item of a range into a single value, one combine step at a time.
- **Capture safety** is the checker's proof that closures handed to worker threads cannot race: shared writes are refused, and only indexed writes through the loop's own index are blessed.
- **Nullary** means taking no parameters -- the shape every `parallel.run` closure must have.

## The three functions at work

```ts
import console from "std/console";

parallel.for(0..3, (i) => {
  console.log(`i=${i}`);
});

const sum = parallel.reduce(0..5, 0, (acc: f64, i: f64) => acc + i);
console.log(`${sum}`);

const results = parallel.run(
  () => 1 + 1,
  () => 2 + 2,
);
console.log(results.join(","));
```

Expected output (the `parallel.for` lines may interleave across threads; the sum and the run results are exact):

```text
i=0
i=1
i=2
10
2,4
```

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `parallel.for` | `for(range, body: (i) => undefined)` | Runs `body(i)` for each `i` in the half-open range; `i` is `isize` |
| `parallel.reduce` | `reduce(range, initial, body: (acc, i) => U): U` | Folds the range into one value; `acc` starts at `initial`'s (widened) kind; the first argument must be a `start..end` range |
| `parallel.run` | `run(...closures: (() => T)[]): T[]` | Runs each nullary closure and yields their results, in argument order |

Read the example piece by piece. `parallel.for(0..3, ...)` visits exactly `0`, `1`, `2`. `parallel.reduce(0..5, 0, ...)` folds `0` through `1, 2, 3, 4` -- the `5` is excluded -- giving the exact sum `10`. `parallel.run` takes any number of nullary closures, runs them on the pool, and returns their results as a list **in argument order**: `2,4`, reliably, even though the closures themselves ran concurrently.

## The rules the checker enforces

- **Closures are synchronous only.** An `async` closure is refused with `CP3912`: pool threads have no event loop, so there is nothing to `await` on. Do not design a `parallel` body around `sleep` or any other awaitable.
- **`parallel.run` closures are nullary, non-generic, and same-kind.** Every closure takes no parameters, none may be generic, and all must return the same kind (`CP3904`) -- the result is a `T[]`, and mixed kinds have no list to live in.
- **Capture safety (`CP3901`/`CP3902`).** Writes to captured state are refused, and unsynchronized shared or indexed mutation of captured state is refused. The blessed exception is an indexed write through the loop's *own* index. Reading captured `const`s is unrestricted -- borrowing them for the synchronous call is safe.
- **Surface errors keep their usual codes.** An unknown member on `parallel` is `CP3305`; a wrong argument count is `CP3403`.

## Pitfalls

- Depending on `parallel.for` print order. Threads interleave; if order matters, collect results with `run` (defined order) or fold them with `reduce` (one exact value).
- Mutating shared state from inside closures "because it worked once." Capture safety exists precisely because that is a race; prefer returning a reduction over mutating shared state.
- Assuming a speedup on tiny ranges. Prefer returning a reduction, and measure before believing -- pool threads are for CPU-bound work split wide enough to matter.
- Writing an `async` body and expecting the checker to sort it out. It refuses, `CP3912`, by design.

## Recap

- `parallel` is ambient: `for` visits a half-open range with `i` as `isize`, `reduce` folds a range from an initial value, and `run` executes nullary closures returning `T[]` in argument order.
- Closures are synchronous only (`CP3912`) -- pool threads have no event loop.
- The checker refuses races (`CP3901`/`CP3902`, with indexed writes through your own index blessed), mixed `run` result kinds (`CP3904`), unknown members (`CP3305`), and arity mismatches (`CP3403`).

Next lesson: [Workers and threads, honestly](./02-workers-and-threads.md).
