---
title: Microtasks, Immediates, and Event Loop Order
---
## What this lesson covers

Not all later work runs at the same later moment. A `queueMicrotask` callback runs at the end of the current turn, before timers. An `await` continuation runs the same way. A `setImmediate` callback runs on the next loop turn, after queued microtasks. This lesson pins those three orderings in one small example.

## The words in plain language

- A **microtask** is work queued to run at the end of the current turn, before timers.
- A **continuation** is the code after an `await` in an async function. It is queued as a microtask and never runs inline, even if the awaited promise is already settled.
- `queueMicrotask(callback): undefined` puts a `() => undefined` callback on the microtask queue. It does not run at the registration line.
- `setImmediate(callback): undefined` runs its callback on the next loop turn, after queued microtasks. It returns `undefined`, and no handle is part of the signature taught here. In the runtime, `setImmediate` is literally a zero-delay timer — the same queue as `setTimeout(callback, 0)`, in registration order — and there is no `clearImmediate` partner.
- A **turn** is the stretch of synchronous code after which the loop drains the microtasks queued during it, before running due timers and immediates.

## One ordering example, read in registration order

Registration order inside the microtask queue matters here: `queueMicrotask` is registered first, inside `main` before the `await`; the `await` continuation is registered second, when `main` suspends at the `await`.

```ts
import console from "std/console";

async function main(): Promise<undefined> {
  console.log("sync: main start");
  queueMicrotask(() => {
    console.log("microtask: queueMicrotask");
  });
  await Promise.resolve(1);
  console.log("microtask: after await");
}

main();
setTimeout(() => {
  console.log("timer: setTimeout 0");
}, 0);
setImmediate(() => {
  console.log("immediate: setImmediate");
});
console.log("sync: top level end");
```

Expected output:

```text
sync: main start
sync: top level end
microtask: queueMicrotask
microtask: after await
timer: setTimeout 0
immediate: setImmediate
```

Read it in order:

1. Calling `main()` starts it synchronously. It prints `sync: main start`, registers the `queueMicrotask` callback first, and reaches the `await`.
2. The `await` suspends `main`, queues its continuation second, and returns control to the top level -- even though `Promise.resolve(1)` is already settled, the continuation never runs inline.
3. The top level registers the zero-millisecond timeout and then the immediate, and prints `sync: top level end`. Both synchronous lines come before any queued callback.
4. The synchronous turn finishes, and the loop runs the queued microtasks in registration order: the `queueMicrotask` callback, then the after-`await` line.
5. Then the delayed work runs, after the microtasks: in this example the timer line prints before the immediate line, and both follow the microtask lines.

The rule to rely on is the group order -- synchronous code first, then microtasks, then delayed timer and immediate work. This lesson does not name a separate phase between a zero-millisecond timer and an immediate; the last two lines above are the registered example, and the group-after-microtasks order is the ordering to build on.

## Await continuations are microtasks

This is the same mechanism behind the caller-before-callee ordering in [Async Functions and await](/language/13-async-programming/promises/02-async-functions-and-await): an async function runs synchronously until its first `await`, its continuation is queued as a microtask, and the caller gets control before that continuation runs. The example above just puts that continuation next to an explicit `queueMicrotask` callback so the registration order is visible.

## The rules, stated plainly

- `queueMicrotask(callback): undefined` runs the callback at the end of the current turn, before timers.
- An `await` continuation is a microtask. It is queued, never run inline, even for an already-settled promise such as `Promise.resolve(1)`.
- Queued microtasks run in registration order: `queueMicrotask` first and the `await` continuation second in the example above.
- `setImmediate(callback): undefined` runs on the next loop turn, after queued microtasks. It is not part of the current turn microtask drain.
- Timers and immediates run after the microtasks in the model taught here. No extra phase between them is named or needed for this example.

## Common pitfalls

- **Expecting `queueMicrotask` to run at the registration line.** It runs at the end of the turn, after the remaining synchronous code.
- **Expecting the line after `await` to run before the caller continues.** Suspending at `await` hands control back first; the continuation runs later as a microtask.
- **Treating `setImmediate` as a microtask.** It runs on the next turn, after the queued microtasks, not with them at the end of the current turn.
- **Building code on a timer-versus-immediate order beyond the grouped rule.** Rely on delayed work following the microtasks, not on an invented phase between a zero-millisecond timer and an immediate.
- **Expecting these callbacks to receive arguments.** `queueMicrotask`, `setImmediate`, and timer callbacks all take no CP3-level arguments in the signatures used here.

## Recap

- Synchronous code runs first in the turn, even for the part of an async function before its first `await`.
- Microtasks run at the end of the turn, before timers, in registration order: an explicit `queueMicrotask` callback and an `await` continuation alike.
- Delayed timer and immediate work runs after the microtasks, with `setImmediate` on the next turn after them.

Next lesson: [Running Async Work Sequentially or Concurrently](/language/13-async-programming/patterns/01-sequential-and-concurrent-async-work).
