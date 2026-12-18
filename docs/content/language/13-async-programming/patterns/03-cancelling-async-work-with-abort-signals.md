---
title: Cancelling Async Work with AbortSignal
---
## What this lesson covers

A timeout is a stop decision made by a clock. Cancellation is a stop decision made by *your program*: a button pressed elsewhere, a sibling task failing, a shutdown beginning. The carrier for that decision is the abort signal, taught here at the level a working programmer needs: the controller, the live fields, the checkpoint, the listener, and signal combination.

## The words in plain language

- An **abort controller** is the button. You make one, keep it, and press it.
- Its **signal** (`controller.signal`) is the wire from the button to anything that should stop. Many operations can share one signal.
- **Abort** fires the signal once: `aborted` becomes true, `reason` carries the reason, listeners fire, and signal-aware work settles as an `AbortError` rejection.
- A **checkpoint** is a place in your own code that asks the signal whether it has fired, using `throwIfAborted()`.

`AbortController` and `AbortSignal` are ambient names -- no import needed -- and the same names are importable from `std/network`.

## The button, the wire, and the checkpoint

```ts
import console from "std/console";

const controller = new AbortController();
console.log(`${controller.signal.aborted} ${controller.signal.reason === ""}`);

controller.abort("stop now");
console.log(`${controller.signal.aborted} ${controller.signal.reason}`);

try {
  controller.signal.throwIfAborted();
  console.log("still running");
} catch (e) {
  console.log("stopped");
}
```

Expected output:

```text
false true
true stop now
stopped
```

Read it in order. Before the press, `signal.aborted` is `false` and `signal.reason` is the empty string -- the reason is empty when none was given. `abort(reason?)` fires the signal once, and both fields are live reads afterwards. `throwIfAborted()` does nothing when the signal has not fired, and throws an `AbortError` when it has -- including the reason, when there is one.

## Checkpoints inside long sequential work

Operations that accept a signal stop on their own. Work that is *yours* stops only where you check. The checkpoint pattern is to call `throwIfAborted()` between steps of a long loop:

```ts
import console from "std/console";

async function count(signal: AbortSignal): Promise<string> {
  let done = "";
  for (const n of [1, 2, 3]) {
    signal.throwIfAborted();
    await sleep(1);
    done = done + `${n}`;
  }
  return done;
}

const cancelled = new AbortController();
cancelled.abort("cancelled at start");
try {
  const result = await count(cancelled.signal);
  console.log(result);
} catch (e) {
  console.log("stopped");
}

const fresh = new AbortController();
const okResult = await count(fresh.signal);
console.log(okResult);
```

Expected output:

```text
stopped
123
```

With an already-aborted signal, the loop throws at its first checkpoint, before any step runs. With a fresh signal, `throwIfAborted()` is a no-op at every checkpoint and the loop completes. Note what the checkpoint does *not* do: it does not interrupt an `await` in flight. It fires when control returns to your code, which is why checkpoints belong between steps -- and why signal-aware operations like `fetch` are the right tool for work that must stop *during* a wait.

## Listeners and combined signals

```ts
import console from "std/console";

const controller = new AbortController();
const combined = AbortSignal.any([
  AbortSignal.timeout(2000),
  controller.signal,
]);
console.log(combined.aborted);

controller.signal.addEventListener("abort", () => {
  console.log("listener fired");
});
controller.abort("user gave up");
console.log(`${combined.aborted} ${combined.reason}`);

// Registered after the abort: the bell already rang.
controller.signal.addEventListener("abort", () => {
  console.log("late listener");
});
```

Expected output:

```text
false
listener fired
true user gave up
```

Two mechanisms on display. `AbortSignal.any([a, b])` bundles signals: the combination aborts, carrying that ingredient's reason, the moment *any* ingredient aborts. The classic use is exactly this one -- a 2-second cap *or* a user cancel, whichever comes first -- and `AbortSignal.timeout(ms)`'s clock starts at creation, here just before use.

`addEventListener("abort", cb)` registers a one-time listener that fires when the abort lands -- and **never if the signal was already aborted** when you registered, as the silent late listener shows. Signals do not re-fire; if you might be late, check `aborted` yourself first.

## The surface in one table

| Member | What it does |
| --- | --- |
| `new AbortController()` | A controller holding one signal: `controller.signal` |
| `controller.abort(reason?)` | Fires the signal once, optionally with a reason string |
| `signal.aborted` | Live `bool`: has the signal fired? |
| `signal.reason` | The reason string, empty when none was given |
| `signal.throwIfAborted()` | Throws `AbortError` when aborted; does nothing otherwise |
| `signal.addEventListener("abort", cb)` | One-time listener; never fires if already aborted |
| `AbortSignal.timeout(ms)` | Self-aborting signal; clock starts at creation |
| `AbortSignal.any(signals)` | Combined signal, aborted with the first ingredient that fires |

The lookup-table version, with the fetch deep dive, is in [Global functions](/api-reference/language-apis/global-functions) and [Errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts).

## `AbortController` and `AbortSignal` are ambient names

The cancellation names need no import: `new AbortController()` holding `controller.signal`, `controller.abort(reason?)`, the live `signal.aborted` flag and `signal.reason` text, `signal.throwIfAborted()` as a checkpoint that throws `AbortError`, the one-time `signal.addEventListener("abort", callback)`, and the two signal factories `AbortSignal.timeout(ms)` (a self-aborting deadline whose clock starts at creation) and `AbortSignal.any(signals)` (aborts when any ingredient aborts). The same names are also importable from `"std/network"`; importing declares a user binding that shadows the ambient one, with identical behaviour. The fetch-side deep dive lives in [network errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts).

## Pitfalls

- Registering an `"abort"` listener on an already-aborted signal and waiting forever. Check `.aborted` yourself.
- Creating `AbortSignal.timeout(...)` early and consuming it late. The budget started at creation.
- Expecting `throwIfAborted()` to interrupt a pending `await`. It is a checkpoint between steps, not a preemption.
- Treating the resulting `AbortError` as a crash. It is your own button, pressed -- catch it, log the reason, and move on.

## Recap

- `AbortController` is the button, `controller.signal` is the wire, and `abort(reason?)` fires it once.
- `aborted` and `reason` are live reads; `throwIfAborted()` turns the signal into a checkpoint inside long loops.
- Abort listeners are one-time and never fire on an already-aborted signal; `AbortSignal.any` combines several stop decisions into one wire.

Next lesson: [parallel.for, parallel.reduce, and parallel.run](/language/13-async-programming/parallel/01-parallel-for-reduce-and-run).
