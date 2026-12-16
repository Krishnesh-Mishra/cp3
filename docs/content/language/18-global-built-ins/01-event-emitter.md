---
title: EventEmitter
---
## What this lesson covers

One ambient family: the **`EventEmitter`** bus, in untyped and fully typed forms. Listeners register for an event name, `emit` calls them in registration order, and the typed form checks names, listeners, and payloads at compile time. Timer teaching has moved to the Asynchronous programming chapter (a compact timer signature table is kept at the end of this lesson); `parallel.*` is not taught here at all — it belongs with the rest of CP3's threading facilities in the standard library's [Concurrency chapter](/standard-library/25-concurrency/), with signatures on the [concurrency reference page](/api-reference/standard-library/concurrency.md).

## The words in plain language

- An **event emitter** is a named-message bus: listeners register for an event name (`on`), and `emit` calls them in registration order.
- A **listener** is the function registered for an event name. Registration is by identity: the exact function value registered is the one that fires, and the exact function value is what `off` removes.
- A **typed event map** is an interface describing each event's handler shape, given to `EventEmitter<Events>` so names and payloads are checked at compile time.
- An **index signature** in the map (`[name: string]: ...`) declares that any dynamic event name is acceptable, which is also the only setting where the wildcard pair `onAny`/`offAny` is legal.
- **Narrowing by guard**: `isValidEventName(name)` proves a dynamic name is declared, and in the guarded branch the name is narrowed so `emit` accepts it.

## `EventEmitter`: the untyped bus

`EventEmitter` is a language builtin -- construct with `new EventEmitter()`, no import. The untyped form's members:

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `on` | `on(event: string, listener): undefined` | Registers `listener`; fires on every matching `emit` |
| `once` | `once(event: string, listener): undefined` | Fires at most once, then is removed |
| `off` | `off(event: string, listener): undefined` | Removes that exact listener registration |
| `emit` | `emit(event: string, ...args): undefined` | Calls every listener for `event`, in registration order |
| `onAny` / `offAny` | wildcard listener registration/removal | Only legal on an index-signature-typed bus (below) |
| `isValidEventName` | `isValidEventName(name: string): bool` | True when `name` is declared (or any name, with an index signature); narrows `name` in the guarded branch |

Listener identity is by registration: two inline arrows are two different listeners, so `off("go", () => { ... })` never removes an earlier `on("go", () => { ... })` with a *different* arrow. Keep a named reference to the listener intended for removal. An emit carries a list of values (up to eight); a listener takes the parameters it declares -- extra emissions are ignored, missing ones arrive as `undefined`.

```ts
import console from "std/console";

const bus = new EventEmitter();
bus.on("go", (a: string, b: f64) => {
  console.log(`${a} ${b}`);
});
bus.emit("go", "x", 1);
```

Expected output:

```text
x 1
```

## Typed buses: `EventEmitter<Events>`

With an interface describing each event's handler shape, the bus checks names, listeners, and payloads at compile time:

```ts
import console from "std/console";

interface Msg {
  id: f64;
  text: string;
}

interface Events {
  hello: (m: Msg) => undefined;
  login: (userId: string) => undefined;
  logout: () => undefined;
}

const bus = new EventEmitter<Events>();
bus.on("hello", (m) => console.log(m.text));   // m is Msg, contextually
bus.emit("hello", { id: 1, text: "hi" });
// bus.on("the-event", (ev) => console.log(ev)); // CP3305: no such event
// bus.emit("hello", "wrong payload");           // CP3401: payload mismatch
```

Expected output:

```text
hi
```

The rules, complete:

- The event name must be a literal, a literal-typed variable, an all-literal union, or the map must declare an index signature (`[name: string]: (m: Msg) => undefined`), which accepts any dynamic event name. Unknown names are `CP3305`; a wrong payload count is `CP3403`; a shape mismatch is `CP3401`.
- Listener parameters are contextually typed from the map (`(m) => ...` sees `Msg`); annotations on the listener must agree with the map, and a handler may not declare more parameters than the map provides.
- A dynamic name on a member-only map is rejected at the `emit` site ("the Events map has concrete event names"); guard with `if (bus.isValidEventName(name))` -- the guarded branch narrows `name` -- or wrap the emit in `try`/`catch`.
- The wildcard pair `onAny`/`offAny` is legal **only** on an index-signature map (on a member-only map every event is named, so a wildcard could never fire). `isValidEventName` returns `bool` for dynamic names and narrows its argument in the true branch.

## Timers moved — and where `parallel` lives now

Timer behaviour -- the event loop, timer ordering, `await sleep(...)`, and `queueMicrotask` -- is now taught in the [Asynchronous programming chapter](/language/16-async-programming), in [Timers](/language/16-async-programming). What stays here is only this compact timer signature reference, so names and shapes remain checkable from this page. No import is needed for the timers; timer callbacks take no CP3-level arguments, and handles are plain `f64`s:

`parallel.*` has left this chapter entirely. It is documented with the other threading facilities in the standard library: the [Concurrency chapter](/standard-library/25-concurrency/) teaches when to use the pool (and when not to), and the [concurrency reference page](/api-reference/standard-library/concurrency.md) carries the `parallel.for`/`reduce`/`run` signatures and safety contract. The Asynchronous programming chapter keeps only a short pointer subchapter that draws the async-vs-parallel line.

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `setTimeout` | `setTimeout(callback, delay): f64` | Runs `callback` once after `delay` milliseconds; returns a handle for `clearTimeout` |
| `setInterval` | `setInterval(callback, interval): f64` | Runs `callback` every `interval` milliseconds until cleared; returns a handle for `clearInterval` |
| `clearTimeout` | `clearTimeout(handle): undefined` | Cancels a pending timeout (a cleared timeout does not keep the loop alive) |
| `clearInterval` | `clearInterval(handle): undefined` | Stops an interval |
| `sleep` | `sleep(ms): Promise<undefined>` | Resolves after `ms`; `await sleep(ms)` suspends the current async function |
| `queueMicrotask` | `queueMicrotask(callback): undefined` | Enqueues the callback on the microtask queue (end of the current turn) |
| `setImmediate` | `setImmediate(callback): undefined` | Runs on the next loop turn — literally a zero-delay timer (the same queue as `setTimeout(cb, 0)`); there is no `clearImmediate` |

## Recap

- `EventEmitter` works untyped (`new EventEmitter()`, `on`/`once`/`off`/`emit`), and fully checked with `EventEmitter<Events>` (names `CP3305`, payloads `CP3401`, counts `CP3403`, wildcard only with an index signature).
- Listener identity is by registration: keep a named reference to the exact listener you intend to remove with `off`; a different inline arrow is a different listener.
- Timers are taught in the [Async Programming chapter](/language/16-async-programming); the table above is the retained signature reference for `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `sleep`, `queueMicrotask`, and `setImmediate` (a zero-delay timer with no clear partner). `parallel.*` lives in the standard library's [Concurrency chapter](/standard-library/25-concurrency/); it is not a global-builtins topic.

Next lesson: [Date Without an Import](/language/18-global-built-ins/02-date-without-an-import).
