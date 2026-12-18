---
title: Async Patterns
---
## What this subchapter covers

Most async programs ask three plain questions: do these waits happen one after another or together, what stops a wait that runs too long, and how does work elsewhere say "stop"? These lessons answer those questions with `sleep`, the `Promise` combinators, and abort signals. They assume you have met `async`/`await` and promises.

## The lessons

1. [Running Async Work Sequentially or Concurrently](./01-sequential-and-concurrent-async-work.md) — the loop-and-`await` trap, `Promise.all`, and what `for await` over a list really does.
2. [Building a Timeout](./02-building-a-timeout.md) — two grounded shapes: racing work against a timer promise, and `AbortSignal.timeout(ms)` for operations that accept a signal.
3. [Cancelling Async Work with AbortSignal](./03-cancelling-async-work-with-abort-signals.md) — `AbortController`, live `aborted`/`reason` fields, `throwIfAborted()` checkpoints, abort listeners, and `AbortSignal.any`.

## Recap

- Await-in-a-loop waits one-after-another; start the promises first, then `Promise.all` waits together and answers in input order.
- A timeout is either a race against a rejecting timer promise, or a real signal passed to an operation that honors signals.
- Abort signals are the shared stop button: `aborted` and `reason` are live, `throwIfAborted()` is the checkpoint, and `AbortSignal.any` combines several stop buttons into one.

Next lesson: [Running Async Work Sequentially or Concurrently](./01-sequential-and-concurrent-async-work.md).
