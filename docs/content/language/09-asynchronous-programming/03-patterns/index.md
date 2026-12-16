---
title: Everyday async patterns
---
## What this lesson covers

Most async programs ask three plain questions: do these waits happen one after another or together, what stops a wait that runs too long, and how does work elsewhere say "stop"? This subchapter answers those questions with `sleep`, the `Promise` combinators, and abort signals. It assumes you have met `async`/`await` and promises; the [Promise API](/api-reference/language-apis/promise.md) is the lookup table for the statics used here.

## The words in plain language

- **Sequential** means one wait finishes before the next wait starts, so the waits add up.
- **Together** means the promises are started first and collected afterwards, so the wait is about as long as the slowest single item.
- A **deadline** is a budget in milliseconds. When the budget ends, the waiting code should stop waiting.
- A **race** settles with whichever promise settles first. It stops *you* waiting; it does not stop the loser from running.
- An **abort signal** is a shared "stop" flag with a reason. Code that accepts a signal, or checks it at checkpoints, can stop when the flag fires.

## The lessons

1. [One at a time, or all at once](./01-one-at-a-time-or-all-at-once.md) -- the loop-and-`await` trap, `Promise.all`, and what `for await` over a list really does.
2. [Building a timeout](./02-building-a-timeout.md) -- two grounded shapes: racing work against a timer promise, and `AbortSignal.timeout(ms)` for operations that accept a signal.
3. [Cancelling work with abort signals](./03-cancelling-with-abort-signals.md) -- `AbortController`, live `aborted`/`reason` fields, `throwIfAborted()` checkpoints, abort listeners, and `AbortSignal.any`.

## Rules to carry through all three lessons

- Calling an `async` function begins execution immediately, so promises passed to `Promise.all` are already running before you wait.
- `Promise.race` only stops waiting. The losing promise keeps running, and a later unhandled rejection is still fatal when the event loop drains.
- A timeout signal's clock starts when the signal is *created*, not when the work starts. Create it just before use.
- Every failure needs a handler: `.catch`/`.catchError`, or `try`/`catch` around the `await`.
- If the work is really computing on many threads rather than waiting, that is the next subchapter: [Parallel work](../04-parallel/index.md).

## Recap

- Await-in-a-loop waits one-after-another; start the promises first, then `Promise.all` waits together and answers in input order.
- A timeout is either a race against a rejecting timer promise, or a real signal passed to an operation that honors signals.
- Abort signals are the shared stop button: `aborted` and `reason` are live, `throwIfAborted()` is the checkpoint, and `AbortSignal.any` combines several stop buttons into one.

Next lesson: [One at a time, or all at once](./01-one-at-a-time-or-all-at-once.md).
