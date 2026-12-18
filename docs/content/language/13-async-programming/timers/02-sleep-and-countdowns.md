---
title: sleep and Countdowns
---
## What this lesson covers

`sleep(ms): Promise<undefined>` is the awaitable timer. `await sleep(500)` suspends the current async function for half a second while other work continues. This lesson uses `sleep` for a countdown, shows why sequential sleeps add up, and pins the surprising case: even `sleep(0)` still yields.

No import is needed for `sleep`. It is an ambient builtin, and awaiting it is legal in an async function or at the top level, exactly like any other `await`.

## The words in plain language

- **`sleep(ms)`** asks for a promise that resolves after `ms` milliseconds. Its type is `Promise<undefined>`: awaiting it gives you `undefined`, not a number.
- **`await sleep(ms)`** pauses only the enclosing async function until the sleep resolves. Other work -- timers, other promises, the main program -- keeps running.
- A **countdown** is a loop that prints, waits, and repeats. Each wait is one sequential `await`, so the waits happen one after another.
- **Sequential sleeps add up**: the second `await sleep(...)` starts only after the first one resumes, so three 100 ms sleeps are three waits in a row, not one shared wait.
- **`sleep(0)` still yields**: awaiting any promise queues the continuation instead of running the next line inline, even when the wait is zero milliseconds.

## A countdown with sleep

```ts
import console from "std/console";

async function countdown(from: f64): Promise<undefined> {
  let n = from;
  while (n > 0) {
    console.log(`tick ${n}`);
    await sleep(100);
    n = n - 1;
  }
  console.log(`liftoff`);
}

await countdown(3);
```

Expected output:

```text
tick 3
tick 2
tick 1
liftoff
```

Read it step by step:

1. Calling `countdown(3)` at the top level runs it synchronously until its first `await`, so `tick 3` prints first.
2. `await sleep(100)` suspends only `countdown`. After the wait resolves, `countdown` resumes, decrements `n`, and prints the next tick.
3. The loop repeats the same way for `tick 2` and `tick 1`, each after its own 100 ms sleep.
4. When the loop ends, `liftoff` prints. The pending sleep work kept the program alive, so the countdown always finishes before exit.

Notice the waits are sequential: each `await sleep(100)` begins only after the previous one has resumed, so the three sleeps add up to three waits in a row between the first tick and liftoff.

## sleep(0) still yields

A zero wait is not an inline no-op. `await` always yields control back to the caller before the continuation runs:

```ts
import console from "std/console";

async function f(): Promise<undefined> {
  console.log(`before sleep`);
  await sleep(0);
  console.log(`after sleep`);
}

f();
console.log(`caller`);
```

Expected output:

```text
before sleep
caller
after sleep
```

1. Calling `f()` runs it synchronously until the `await sleep(0)`, so `before sleep` prints first.
2. At the `await`, `f` pauses and returns control to the caller, even though the wait is zero milliseconds.
3. The caller prints `caller`, and only later does `f` resume and print `after sleep`.

## The rules, stated plainly

- The signature is `sleep(ms): Promise<undefined>`. No import is needed, and the awaited value is `undefined`.
- `await` is legal in async functions and at the top level only. In a plain function it is error `CP3506`.
- `await sleep(ms)` suspends only the current async function. The rest of the program carries on.
- Sequential `await sleep(...)` calls add up: each sleep starts after the previous await resumes.
- `await sleep(0)` still suspends the current async function and yields to the caller; the following line never runs inline at the `await`.

## Common pitfalls

- **Expecting `sleep` to freeze the whole program.** It pauses one async function; other pending work keeps running.
- **Awaiting `sleep` in a non-async function.** That is `CP3506`. Mark the function `async`, or move the await to the top level.
- **Expecting sequential sleeps to overlap.** Sleeps written one after another in one async function run one after another, so their waits add up.
- **Expecting `sleep(0)` to be an inline no-op.** It still yields: caller before continuation is the normal order.
- **Using `sleep` to measure how long code took.** `sleep` schedules a wait; a stopwatch measures a duration. See [Time and stopwatches](/standard-library/21-time).

## Recap

- `sleep(ms): Promise<undefined>` is the awaitable timer; `await sleep(ms)` suspends only the current async function.
- A countdown loop of print, `await sleep`, decrement prints `tick 3`, `tick 2`, `tick 1`, `liftoff` and finishes before exit.
- Sequential sleeps add up, and `sleep(0)` still yields to the caller before the continuation runs.

Next lesson: [setInterval and Repeating Timers](/language/13-async-programming/timers/03-setinterval-and-repeating-timers).
