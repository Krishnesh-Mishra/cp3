---
title: Promises
---
## What this subchapter covers

A promise is a handle for a result that is not ready yet. Code that asks for the result gets the promise now, and the answer is delivered later when the promise settles. These lessons teach promises themselves: what they are, how `async` functions and `await` use them in depth, how to chain work with `then`, `catch`, and `finally`, and how to wait for many promises at once with `Promise.all`, `Promise.race`, `Promise.any`, and `Promise.allSettled`.

## The lessons

1. [What Is a Promise?](./01-what-is-a-promise.md) — states, settle once, already-settled promises, hand-built promises, and resolver pairs.
2. [Async Functions and await](./02-async-functions-and-await.md) — eager starts, why `await` always yields, top-level `await`, plain values, and return adoption.
3. [Promise Chaining: then, catch, and finally](./03-promise-chaining-then-catch-and-finally.md) — chaining handlers on a promise and handling failure without `await`.
4. [Waiting for Multiple Promises](./04-waiting-for-multiple-promises.md) — `Promise.all`, `Promise.race`, `Promise.any`, and `Promise.allSettled`, and how to choose between them.

## Recap

- A promise settles exactly once: fulfilled with a value or rejected with an `Error`.
- An `async` function returns plain values inside its body and a promise to its caller.
- `then` chains steps, `catch` handles failure, `finally` passes the original outcome through, and the combinators wait for many inputs.

Next lesson: [What Is a Promise?](./01-what-is-a-promise.md).
