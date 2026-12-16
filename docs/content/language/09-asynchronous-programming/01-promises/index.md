---
title: "Promises: a result that arrives later"
---
## What this chapter covers

A promise is a handle for a result that is not ready yet. Code that asks for the result gets the promise now, and the answer is delivered later when the promise settles. This avoids freezing the whole program while slower work finishes.

Some work cannot finish now: reading input, waiting out a timer, or answering a network request. A promise lets that work run in the background while the rest of the program continues, and lets the waiting code resume when the answer arrives.

This chapter teaches promises themselves: what they are, how `async` functions and `await` use them in depth, how to chain work with `then`, `catch`, and `finally`, and how to wait for many promises at once with `Promise.all`, `Promise.race`, `Promise.any`, and `Promise.allSettled`.

## The words in plain language

- A **promise** is a handle for a future result: `Promise<T>` means a `T` is coming, and it may already be here.
- To **settle** is to reach a final outcome. A promise settles exactly once.
- To **fulfill** is to succeed with a value. The settled state is called **fulfilled**.
- To **reject** is to fail with an `Error`. The settled state is called **rejected**.
- To **adopt** a promise is for an outer promise to follow an inner promise, instead of wrapping it in another promise.

## The four lessons in this chapter

1. [What a promise is](./01-what-a-promise-is.md) -- states, settle once, already settled promises, hand-built promises, and resolver pairs.
2. [Async functions and await, in depth](./02-async-functions-and-await.md) -- eager starts, yields at `await`, top-level `await`, and return adoption.
3. [then, catch, and finally](./03-then-catch-and-finally.md) -- chaining handlers on a promise and handling failure without `await`.
4. [Waiting for many things at once](./04-waiting-for-many-things.md) -- `Promise.all`, `Promise.race`, `Promise.any`, and `Promise.allSettled`, and how to choose between them.

## Before you start

Read [Async functions](../../02-functions/01-functions-and-closures/05-async-functions.md) first. It introduces `async`, `await`, and the basic ordering rule that this chapter goes deeper on.

For lookup tables, see the [Promise API reference](../../../api-reference/language-apis/promise.md) and [Objects, promises, and errors](../../99-global-builtins/02-objects-promises-and-errors.md).

## The main idea, in one paragraph

Calling an async function starts it right away and returns a promise. The function runs until its first `await`, pauses, and the rest of the program keeps going. When the awaited work settles, the function resumes with the value, or raises the failure where the `await` sits. The promise settles exactly once: either fulfilled with a value or rejected with an `Error`.

## Common mistakes this chapter prevents

- Expecting the code after `await` to run inline. `await` always yields, even for an already settled promise.
- Wrapping a returned promise in another promise. Returning a promise adopts it, so there is no promise of a promise.
- Leaving a rejection with no `await` and no `catch` attached. An unhandled rejection is fatal when the event loop drains.

## Recap

- A promise settles exactly once: fulfilled with a value or rejected with an `Error`.
- An `async` function returns plain values inside its body and a promise to its caller.
- `then` chains steps, `catch` handles failure, `finally` passes the original outcome through, and the combinators wait for many inputs.

Next lesson: [What a promise is](./01-what-a-promise-is.md).
