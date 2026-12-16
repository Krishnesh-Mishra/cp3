---
title: Waiting with timers and the event loop
---
## What this lesson covers

Waiting is what a program does between starting work and the moment that work is due. A timer does not run its callback inline and it does not freeze the rest of the program -- it schedules the callback for later and the event loop runs it when its turn comes.

This subchapter teaches the ambient timer names: they need no import, they return plain `f64` handles, and they stay useful only if you know when pending work keeps a program alive and when it does not.

## The words in plain language

- The **event loop** is the runtime scheduler: it runs synchronous code, then queued microtasks, then due timers and immediates, and waits for more work if any remains.
- A **turn** is the stretch of synchronous code after which the loop drains the microtasks queued during that stretch.
- **Pending work** is scheduled timer work that has neither fired nor been cleared. A program with no pending work exits; pending timers keep it alive.
- A **timer handle** is the plain `f64` that `setTimeout` and `setInterval` return and that the matching `clearTimeout` or `clearInterval` consumes.
- A **delay** is a wait in milliseconds: the gap after which a timeout fires, or the gap between interval firings.
- A **callback** is a function taking no CP3-level arguments that a timer runs later, when it is due.
- A **microtask** is work queued to run at the end of the current turn, before timers: a `queueMicrotask` callback, or a promise continuation after `await`.
- An **immediate** is work registered with `setImmediate`: it runs on the next loop turn, after queued microtasks.

## How a turn runs

The model used in this subchapter has only the steps below. No extra phases are named, and none are needed to explain every example that follows.

1. Synchronous code runs and may register timers, immediates, and microtasks.
2. When synchronous code finishes a turn, the loop runs the queued microtasks, at the end of that turn and before timers.
3. Then due timers and immediates run.
4. If pending work remains, the loop waits for more work and the program stays alive. With nothing pending, the program exits.

That order is why a line of synchronous code after a `setTimeout` call prints before the timer callback -- yet the callback still prints before exit, because the pending timer kept the program alive after the synchronous code ended.

## Measuring is a different job

Timers schedule later work. Stopwatches from `std/time` only measure how long something took: they start, report an elapsed duration, and stop. They have no scheduling at all -- a stopwatch never wakes you later. Use a timer to wait for a moment, and a stopwatch to measure a duration; see [Time and stopwatches](/standard-library/21-time.md).

## The map of this subchapter

Read them in order -- each lesson uses only the names taught before it.

- [setTimeout and clearing timers](./01-settimeout-and-clearing.md) -- schedule one callback, keep its `f64` handle, and cancel it with `clearTimeout`.
- [sleep: awaiting time itself](./02-sleep-and-countdowns.md) -- pause only the current async function with `await sleep(ms)`.
- [Repeating work with setInterval](./03-repeating-with-setinterval.md) -- run a callback every interval until `clearInterval` stops it.
- [Microtasks, immediates, and ordering](./04-microtasks-and-immediates.md) -- pin sync code, microtasks, and delayed work into one ordering.

## Recap

- Timers are ambient `f64`-handle functions over the event loop; no import is needed.
- Pending timers keep the program alive, a program with no pending work exits, and cleared timers do not hold the loop open.
- A stopwatch measures duration and never schedules; a timer schedules and never measures for you.

Next lesson: [setTimeout and clearing timers](./01-settimeout-and-clearing.md).
