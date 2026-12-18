---
title: Timers
---
## What this subchapter covers

Waiting is what a program does between starting work and the moment that work is due. A timer does not run its callback inline and it does not freeze the rest of the program — it schedules the callback for later, and the event loop runs it when its turn comes. The timer names are ambient: they need no import, they return plain `f64` handles, and they stay useful only if you know when pending work keeps a program alive and when it does not.

## The lessons

1. [setTimeout and Clearing Timers](./01-settimeout-and-clearing-timers.md) — schedule one callback, keep its `f64` handle, and cancel it with `clearTimeout`.
2. [sleep and Countdowns](./02-sleep-and-countdowns.md) — pause only the current async function with `await sleep(ms)`.
3. [setInterval and Repeating Timers](./03-setinterval-and-repeating-timers.md) — run a callback every interval until `clearInterval` stops it.
4. [Microtasks, Immediates, and Event Loop Order](./04-microtasks-immediates-and-event-loop-order.md) — pin sync code, microtasks, and delayed work into one ordering.

## Recap

- Timers are ambient `f64`-handle functions over the event loop; no import is needed.
- Pending timers keep the program alive; cleared timers do not hold the loop open.
- A stopwatch measures duration and never schedules; a timer schedules and never measures for you.

Next lesson: [setTimeout and Clearing Timers](./01-settimeout-and-clearing-timers.md).
