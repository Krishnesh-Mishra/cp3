---
title: setInterval and Repeating Timers
---
## What this lesson covers

`setInterval(callback, interval)` runs a callback every `interval` milliseconds until it is cleared, and returns an `f64` handle. `clearInterval(handle)` stops the repeating timer. This lesson teaches the repeating half of the timer pair, why an uncleared interval keeps a program running, and the standard trick of a callback that clears its own handle captured in a `let`.

No import is needed for either name. Like `setTimeout`, an interval is an ambient builtin over the event loop.

## The words in plain language

- An **interval** is a gap in milliseconds between one firing of the callback and the next.
- A **callback** is a function taking no CP3-level arguments that the interval runs on every firing.
- A **timer handle** is the plain `f64` returned by `setInterval`, passed to `clearInterval` to stop the interval.
- `clearInterval(handle): undefined` stops a repeating timer, so no further firings happen.
- A **pending interval** has been scheduled and not yet cleared. Each future firing is still ahead of it, so it counts as pending timer work.

## Repeating until cleared

The counter below stops itself: on the third firing it clears its own handle, captured in the `let` variable `handle`.

```ts
import console from "std/console";

let ticks: f64 = 0;
let handle = setInterval(() => {
  ticks = ticks + 1;
  console.log(`tick ${ticks}`);
  if (ticks >= 3) {
    clearInterval(handle);
  }
}, 10);

console.log(`scheduled`);
```

Expected output:

```text
scheduled
tick 1
tick 2
tick 3
```

Read it in order:

1. Registration returns immediately with the `f64` handle, and `scheduled` prints before the first tick, because the first callback runs after the interval gap, not inline at registration.
2. Each firing increments the captured `let` variable `ticks` and prints it.
3. On the third firing the callback calls `clearInterval(handle)`. The handle assignment had already completed before the first tick, because `setInterval` returned during registration and the callback first runs a full gap later.
4. Once cleared, the interval stops repeating. With no interval pending and nothing else pending, the program can exit after `tick 3`.

## Why forgetting to clear matters

Put two sourced statements together:

1. `setInterval` runs the callback again and again, every interval, until cleared.
2. While timers are pending the program stays alive; with nothing pending, it exits.
3. An interval that has not been cleared still has future firings ahead of it, so it remains pending timer work.
4. Therefore a program with an uncleared interval does not exit on its own. It stays running while that interval remains pending.

A one-off timeout is different: once it fires, it is no longer pending, and the program may exit. An interval has no final firing built in -- it keeps having a next firing until something clears it. That is why forgetting `clearInterval` does not just print extra ticks; it keeps the whole program alive.

## setTimeout and setInterval side by side

| Name | Callback runs | Stop it with |
| --- | --- | --- |
| `setTimeout(callback, delay): f64` | Once, after `delay` milliseconds, unless cleared before | `clearTimeout(handle)` |
| `setInterval(callback, interval): f64` | Every `interval` milliseconds, until cleared | `clearInterval(handle)` |

Both handles are the same plain `f64` kind. Use the matching `clear*` name from the table for the handle you saved.

## The rules, stated plainly

- The signatures are `setInterval(callback, interval): f64` and `clearInterval(handle): undefined`. No import is needed.
- An interval callback runs every interval until cleared; there is no built-in firing count in the signature.
- `clearInterval(handle)` stops the interval, so no later firings happen.
- A pending interval keeps the program alive. After it is cleared, and nothing else is pending, the program can exit.
- A callback that stops itself reads its own handle from a `let` variable, as in the example, and calls `clearInterval` on that handle when its stopping condition is met.

## Common pitfalls

- **Expecting one firing, like a timeout.** Without a clear, the callback keeps firing every interval.
- **Forgetting to clear, or discarding the handle.** An uncleared interval remains pending forever, so the program does not exit on its own.
- **Storing the handle where the callback cannot reach it.** A self-stopping callback needs the handle in a `let` variable it can read when it fires.
- **Expecting the program to exit when synchronous code finishes.** A pending interval keeps it alive after the synchronous lines are done.
- **Expecting a fixed number of ticks with no clear call.** The signature has no count argument; stopping after N ticks means clearing the interval yourself, as `tick 3` does above.
- **Reaching for `clearTimeout` on an interval handle.** The signatures pair `setInterval` with `clearInterval`; keep the matching pair.

## Recap

- `setInterval(callback, interval): f64` repeats its callback every interval until `clearInterval(handle)` stops it.
- A callback can stop itself by clearing the handle captured in its `let` variable, and then the program can exit.
- Forgetting to clear leaves a pending interval ahead of every future firing, so the program does not exit on its own.

Next lesson: [Microtasks, Immediates, and Event Loop Order](/language/13-async-programming/timers/04-microtasks-immediates-and-event-loop-order).
