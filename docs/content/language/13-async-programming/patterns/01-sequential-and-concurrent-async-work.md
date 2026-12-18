---
title: Running Async Work Sequentially or Concurrently
---
## What this lesson covers

The single most common async mistake: awaiting each item inside a loop, which silently turns parallel waits into sequential ones. This lesson shows the trap with `sleep`, the fix with `Promise.all`, and what `for await` over a list actually does (it unwraps items one by one -- it is the ordinary loop, not an async iterator protocol).

## The words in plain language

- **Sequential await** means each `await` finishes before the next statement runs. Waits add up.
- **Started promises** means the `async` calls were made first. Calling an `async` function begins execution immediately, so the waits are already in flight.
- **`Promise.all(list)`** waits for every promise in the list and fulfills with every value in input order. The first rejection rejects the whole thing.
- **`for await (const x of xs)`** binds the *awaited* value of each item in turn. A promise of nothing becomes `undefined`; anything else is its own value.

## One at a time: the trap

```ts
import console from "std/console";

async function load(id: f64, ms: f64): Promise<f64> {
  await sleep(ms);
  return id * 10;
}

for (const id of [1, 2, 3]) {
  const value = await load(id, 30);
  console.log(`${value}`);
}
```

Expected output:

```text
10
20
30
```

The output looks harmless, and that is the trap. Each `load` sleeps for 30 ms, the loop awaits it, and only then does the next `load` start. The waits add up: three 30 ms sleeps take roughly 90 ms of waiting, even though nothing in the work itself depends on the previous item. Sequential is correct when each step genuinely needs the previous answer -- and a silent waste when it does not.

## All at once: start first, then wait together

```ts
import console from "std/console";

// using load(id, ms) from the first example
const pending = [load(1, 30), load(2, 30), load(3, 30)];
const values = await Promise.all(pending);
console.log(values.join(","));
```

Expected output:

```text
10,20,30
```

Same helper, same sleeps, different schedule. Each `load(...)` call starts running immediately when it is evaluated, so all three sleeps are in flight together. `Promise.all` then collects the answers. The total wait is about as long as the *slowest* single item (roughly one 30 ms sleep here), not the sum. Two guarantees make this safe to use by default for independent items:

- The fulfilled list arrives in **input order**, even if a later item finishes first.
- Plain values in the list count as already-settled promises, so mixed lists like `[1, Promise.resolve(2), 3]` are accepted, and `await` on a non-promise yields that value unchanged.

The first rejection rejects the whole `Promise.all`. If some items may fail without dooming the rest, that is `Promise.allSettled`'s job (see the [Promise API](/api-reference/language-apis/promise)) -- reaching for it is a deliberate choice, not the default.

## `for await` over a list: unwrapping, one by one

```ts
import console from "std/console";

const items = [Promise.resolve("first"), Promise.resolve("second")];
for await (const item of items) {
  console.log(item);
}
```

Expected output:

```text
first
second
```

`for await` is the ordinary loop with unwrapping: each item is awaited, and the loop body binds the awaited value. It is legal inside `async` functions and at the top level. What it is *not* is a concurrency tool: it visits items in turn and does not collect a `Promise.all`-style result list. These promises were already settled, so there was nothing to overlap -- if the items were still running, `for await` would still take them one after another. Reach for `for await` when you want to *visit* awaited values in order; reach for start-first-plus-`Promise.all` when you want the waits to overlap.

## Measuring, briefly

Instruction is full of sleep arithmetic, but real programs should measure. The [time page](/standard-library/21-time) gives you a monotonic stopwatch from `std/time`: `time.stopwatch()`, then `start()`, `stop()`, and `elapsed()` in fractional milliseconds. Time both shapes on your own workload before assuming a speedup -- and note that `elapsed()` is never negative, but its exact value rightly depends on the machine, which is why this lesson's expected outputs use values and labels, not timings.

## Pitfalls

- Awaiting inside a loop over independent items is the sequential trap, even when each individual await looks innocent.
- `Promise.all` preserves input order, not completion order. Do not read the output list as a finish-order log.
- `for await` unwraps; it does not parallelize. Starting the promises first is what overlaps the waits.
- A failed promise with no handler is fatal when the loop drains. Handle failures with `.catch`/`.catchError` or `try`/`catch` around the `await`.

## Recap

- Await-in-a-loop waits one-after-another; the sleeps add up.
- Start the promises first, then `Promise.all`: the waits overlap, the total is about the slowest item, and answers arrive in input order.
- `for await` over a list is the ordinary loop bound to awaited values -- visiting, not collecting, and not an async iterator protocol.

Next lesson: [Building a timeout](/language/13-async-programming/patterns/02-building-a-timeout).
