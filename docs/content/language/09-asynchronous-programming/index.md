---
title: Asynchronous programming
---
## What this lesson covers

Much of a real program is waiting: for a timer, for input, for a network answer, for a file. **Asynchronous** programming is how CP3 waits without freezing -- the waiting function pauses, everything else keeps running, and the paused function resumes when its result arrives. This chapter teaches that whole subject properly, in four subchapters: promises, timers and the event loop, everyday patterns (including cancelling work), and parallel threads for CPU-bound work.

You met the foundations in [Async functions](../02-functions/01-functions-and-closures/05-async-functions.md) -- `async`, `await`, top-level `await`, and the ordering rule that `await` always yields. This chapter assumes those, plus `try`/`catch` from [Errors](../06-modules-and-errors/02-errors.md), and goes deep.

## The words in plain language

- A **promise** is a handle for a future result: `Promise<T>` means "a `T` is coming". It **settles** exactly once -- **fulfilled** with a value, or **rejected** with an `Error`.
- **`await`** pauses the enclosing async function until the awaited promise settles, then resumes with its value. Pausing is per-function; the rest of the program keeps running.
- The **event loop** is the runtime scheduler for one thread: it runs queued **microtasks** (promise continuations, `queueMicrotask`) at the end of the current turn, then due timers and immediates, then waits for more work. A program with pending work stays alive; with nothing pending it exits.
- A **timer** waits for time to pass, then runs a callback. `sleep(ms)` is the awaitable timer; `setTimeout`/`setInterval` return plain `f64` handles for their `clear*` partners.
- **Parallel** is a different thing from async: `parallel.*` and workers run synchronous code on real pool threads, for CPU-bound work. Async pauses on one event loop; parallel spreads across threads.

## The map of this chapter

### Promises: a result that arrives later

- [What a promise is](./01-promises/01-what-a-promise-is.md) -- states, settling once, already-settled promises, building promises by hand, and bridging callbacks.
- [Async functions and await, in depth](./01-promises/02-async-functions-and-await.md) -- eager start, why `await` always yields, adoption, and where `await` is legal.
- [then, catch, and finally](./01-promises/03-then-catch-and-finally.md) -- chaining handlers, catching failures, cleanup that always runs, and why unhandled rejections are fatal.
- [Waiting for many things at once](./01-promises/04-waiting-for-many-things.md) -- `Promise.all`, `race`, `any`, and `allSettled`, compared side by side.

### Waiting with timers and the event loop

- [setTimeout and clearing timers](./02-timers/01-settimeout-and-clearing.md) -- one-off timers, handles, and cancelling before they fire.
- [sleep: awaiting time itself](./02-timers/02-sleep-and-countdowns.md) -- the awaitable timer, countdowns, and why sequential sleeps add up.
- [Repeating work with setInterval](./02-timers/03-repeating-with-setinterval.md) -- repeating timers, and stopping them before they stop you.
- [Microtasks, immediates, and ordering](./02-timers/04-microtasks-and-immediates.md) -- the turns of the event loop, and predicting print order.

### Everyday async patterns

- [One at a time, or all at once](./03-patterns/01-one-at-a-time-or-all-at-once.md) -- the sequential-await trap, starting work before awaiting it, and `for await`.
- [Building a timeout](./03-patterns/02-building-a-timeout.md) -- racing work against a deadline, and `AbortSignal.timeout` for signal-aware operations.
- [Cancelling work with abort signals](./03-patterns/03-cancelling-with-abort-signals.md) -- `AbortController` checkpoints, combining signals, and listening for cancellation.

### Parallel work: threads, not just waiting

- [parallel.for, parallel.reduce, parallel.run](./04-parallel/01-parallel-for-reduce-and-run.md) -- CPU work split across pool threads, with the checker's capture-safety rules.
- [Workers and threads, honestly](./04-parallel/02-workers-and-threads.md) -- the ambient `Worker`/`Thread` names, their strict entry contract, and where the deep machinery lives.

## Recap

- A promise settles once; `await` unwraps it, pausing only the current function. Unhandled rejections fail the program -- always attach a handler or `try`/`catch`.
- Timers drive the event loop: microtasks first, then immediates and due timers; pending timers keep the program alive.
- Start promises before awaiting them when order does not matter; use signals to cancel; use `parallel`/workers, not `async`, for CPU-heavy work.

Next lesson: [What a promise is](./01-promises/01-what-a-promise-is.md).
