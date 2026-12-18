---
title: setTimeout and Clearing Timers
---
## What this lesson covers

`setTimeout(callback, delay)` runs a callback once, after `delay` milliseconds, and returns an `f64` handle for it. `clearTimeout(handle)` cancels that pending timeout. This lesson teaches both halves: how a pending timeout keeps the program alive until it fires, and why a cleared timeout neither fires nor holds the loop open.

There is no import for either name. They are ambient builtins, driven by the runtime event loop.

## The words in plain language

- A **callback** is a function taking no CP3-level arguments, written as `() => undefined`, that the timer runs when the delay has passed.
- The **delay** is a wait in milliseconds: `setTimeout(callback, 10)` asks for the callback after about ten milliseconds, not now.
- A **timer handle** is the plain `f64` returned by `setTimeout`. Save it in a variable if you may need to cancel the timeout later.
- A **pending timeout** has been scheduled and has neither fired nor been cleared yet. Pending timer work keeps the program alive.
- **Cancelled** means `clearTimeout` ran while the timeout was still pending.

## Scheduling one callback and cancelling another

Save the handle from the timeout you cancel, and let the other timeout stay pending:

```ts
import console from "std/console";

const cancelled = setTimeout(() => {
  console.log("cancelled timer fired");
}, 10);
clearTimeout(cancelled);

setTimeout(() => {
  console.log("timer fired");
}, 0);

console.log("sync code finished");
```

Expected output:

```text
sync code finished
timer fired
```

Read the order step by step:

1. `setTimeout` registers each callback and returns a handle. It does not call either callback inline.
2. `clearTimeout(cancelled)` cancels the ten-millisecond timeout while it is still pending, so its line never appears.
3. The synchronous `console.log` runs in the current turn, before any timer callback.
4. The zero-millisecond timeout is still pending after the synchronous code ends, so the program stays alive and that callback runs before exit.

The cancelled line is absent for a reason, not by luck: a cancelled timeout never fires, and being cleared it does not hold the loop open either. The remaining pending timeout is what held the program up long enough to print its line.

## Clearing after firing is harmless

`clearTimeout` on a handle whose callback has already fired is not an error. It is simply too late, and too late is harmless:

```ts
import console from "std/console";

const handle = setTimeout(() => {
  console.log(`timer fired`);
}, 0);

setTimeout(() => {
  clearTimeout(handle);
  console.log(`cleared after firing`);
}, 10);
```

Expected output:

```text
timer fired
cleared after firing
```

The zero-millisecond timer fires first, because its shorter delay elapses first. When the ten-millisecond timer runs, the handle it clears belongs to a timeout that already fired. `clearTimeout(handle)` does nothing harmful, and the second callback continues normally.

## The rules, stated plainly

- The signature is `setTimeout(callback, delay): f64`, where the callback is `() => undefined` and the delay is in milliseconds. No import is needed.
- A timeout that is not cleared runs its callback once, after the delay.
- `clearTimeout(handle): undefined` cancels a pending one-off timer. A cleared timeout never fires and does not keep the loop alive.
- While a timeout is pending the program stays alive, even after synchronous code has finished. With nothing pending, it exits.
- Clearing a handle after its timeout already fired is harmless.

## Common pitfalls

- **Expecting the callback to run inline.** Registering a timeout never calls the callback at that line; synchronous code after the call still runs first.
- **Discarding the handle.** `setTimeout` returns an `f64` handle. If you do not save it, you have nothing to pass to `clearTimeout` when you later want to cancel.
- **Assuming synchronous code ending means exit.** A pending timeout keeps the program alive after the top-level synchronous lines are done.
- **Assuming a cancelled timer still fires or still holds the loop open.** Being cleared is exactly what removes both effects.
- **Expecting the timer to pass arguments to the callback.** Timer callbacks take no CP3-level arguments; read any values the callback needs from its surrounding scope.

## Recap

- `setTimeout(callback, delay): f64` schedules one callback to run once after a delay in milliseconds.
- `clearTimeout(handle)` cancels a pending timeout: it never fires and does not keep the loop alive. Clearing too late is harmless.
- A pending timeout keeps the program alive until it fires; synchronous code after the registration still prints first.

Next lesson: [sleep and Countdowns](/language/13-async-programming/timers/02-sleep-and-countdowns).
