---
title: Async Programming
---
## What this chapter covers

Much of a real program is waiting: for a timer, for input, for a network answer, for a file. **Async** programming is how CP3 waits without freezing — the waiting function pauses, everything else keeps running, and the paused function resumes when its result arrives. This chapter teaches that whole subject in order: promises, `async`/`await`, chaining, waiting for many things, timers and the event loop, everyday patterns (including cancelling work), and a closing pointer on parallel threads.

Threading itself is not an async topic: `parallel.*`, workers, and `SharedResource` are taught in the standard library's [Concurrency chapter](/standard-library/25-concurrency/). The last two lessons here draw that line.

## The words in plain language

- A **promise** is a handle for a future result: `Promise<T>` means "a `T` is coming". It **settles** exactly once — **fulfilled** with a value, or **rejected** with an `Error`.
- **`await`** pauses the enclosing async function until the awaited promise settles, then resumes with its value. Pausing is per-function; the rest of the program keeps running. An async call starts **eagerly** (synchronously to its first `await`), and every `await` **yields** to a queued microtask continuation — even for already-settled promises.
- The **event loop** is the runtime scheduler for one thread: it runs queued **microtasks** (promise continuations, `queueMicrotask`) at the end of the current turn, then due timers and immediates, then waits for more work. A program with pending work stays alive; with nothing pending it exits.
- A **timer** waits for time to pass, then runs a callback. `sleep(ms)` is the awaitable timer; `setTimeout`/`setInterval` return plain `f64` handles for their `clear*` partners.
- An **abort signal** is a shared "stop" flag with a reason: `AbortController` holds the button, `signal` is the wire, and cooperative code checks it at checkpoints.
- **Parallel** is a different thing from async: `parallel.*` and workers run synchronous code on real pool threads, for CPU-bound work. Async pauses on one event loop; parallel spreads across threads.

## The map of this chapter

### Promises

- [What Is a Promise?](/language/13-async-programming/promises/01-what-is-a-promise) — states, settling once, already-settled promises, building promises by hand, and bridging callbacks.
- [Async Functions and await](/language/13-async-programming/promises/02-async-functions-and-await) — eager starts, why `await` always yields, top-level `await`, plain values, and return adoption.
- [Promise Chaining: then, catch, and finally](/language/13-async-programming/promises/03-promise-chaining-then-catch-and-finally) — chaining handlers, catching failures, cleanup that always runs, and why unhandled rejections are fatal.
- [Waiting for Multiple Promises](/language/13-async-programming/promises/04-waiting-for-multiple-promises) — `Promise.all`, `race`, `any`, and `allSettled`, compared side by side, plus the complete `Promise` statics table.

### Timers and the event loop

- [setTimeout and Clearing Timers](/language/13-async-programming/timers/01-settimeout-and-clearing-timers) — one-off timers, handles, and cancelling before they fire.
- [sleep and Countdowns](/language/13-async-programming/timers/02-sleep-and-countdowns) — the awaitable timer, countdowns, and why sequential sleeps add up.
- [setInterval and Repeating Timers](/language/13-async-programming/timers/03-setinterval-and-repeating-timers) — repeating timers, and stopping them before they stop you.
- [Microtasks, Immediates, and Event Loop Order](/language/13-async-programming/timers/04-microtasks-immediates-and-event-loop-order) — the turns of the event loop, and predicting print order.

### Async patterns

- [Running Async Work Sequentially or Concurrently](/language/13-async-programming/patterns/01-sequential-and-concurrent-async-work) — the sequential-await trap, starting work before awaiting it, and `for await`.
- [Building a Timeout](/language/13-async-programming/patterns/02-building-a-timeout) — racing work against a deadline, and `AbortSignal.timeout` for signal-aware operations.
- [Cancelling Async Work with AbortSignal](/language/13-async-programming/patterns/03-cancelling-async-work-with-abort-signals) — `AbortController` checkpoints, combining signals, and listening for cancellation.

### Parallel work (pointer)

- [parallel.for, parallel.reduce, and parallel.run](/language/13-async-programming/parallel/01-parallel-for-reduce-and-run) — where the pool functions are taught now (the standard library's Concurrency chapter), and why they left this chapter.
- [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads) — where workers are taught now: the Concurrency chapter's Workers page, plus the reference page.

## Recap

- A promise settles once; `await` unwraps it, pausing only the current function. Unhandled rejections fail the program — always attach a handler or `try`/`catch`.
- Timers drive the event loop: microtasks first, then immediates and due timers; pending timers keep the program alive.
- Start promises before awaiting them when order does not matter; use signals to cancel; for CPU-heavy work use real threads (`parallel`/workers from [Concurrency](/standard-library/25-concurrency/)), not `async`.

Next lesson: [What Is a Promise?](/language/13-async-programming/promises/01-what-is-a-promise).
