---
title: Timers, events, and parallel
---
## What this lesson covers

Three ambient families that drive a running program: **timers** tied to the event loop, the **`EventEmitter`** bus (in untyped and fully typed forms), and **`parallel`** (real multi-thread CPU work over ranges). Each is taught with its checked signatures and the rules the compiler enforces.

## The words in plain language

- The **event loop** is the runtime's scheduler: when synchronous code finishes a turn, it runs queued microtasks, then due timers/immediates, then waits for more work. A program with no pending work exits; pending timers keep it alive.
- A **timer handle** is the plain `number` that `setTimeout`/`setInterval` return and the matching `clear*` function consumes.
- A **microtask** is work queued to run at the end of the current turn, before timers (`queueMicrotask`, and promise continuations after `await`).
- An **event emitter** is a named-message bus: listeners register for an event name (`on`), and `emit` calls them in registration order.
- A **range** `start..end` is a half-open interval of integers: `start` included, `end` excluded. `parallel.for`/`parallel.reduce` iterate exactly these.
- **Capture safety** (for `parallel`) is the checker's proof that closures given to worker threads do not race: shared writes are refused (`CP3901`/`CP3902`), async closures are refused (`CP3912`).

## Timers and the event loop

No import is needed; the runtime drives them. Timer callbacks take no CP3-level arguments, and handles are plain `number`s:

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `setTimeout` | `setTimeout(callback, delay): number` | Runs `callback` once after `delay` milliseconds; returns a handle for `clearTimeout` |
| `setInterval` | `setInterval(callback, interval): number` | Runs `callback` every `interval` milliseconds until cleared; returns a handle for `clearInterval` |
| `clearTimeout` | `clearTimeout(handle): undefined` | Cancels a pending timeout (a cleared timeout does not keep the loop alive) |
| `clearInterval` | `clearInterval(handle): undefined` | Stops an interval |
| `sleep` | `sleep(ms): Promise<undefined>` | Resolves after `ms`; `await sleep(ms)` suspends the current async function |
| `queueMicrotask` | `queueMicrotask(callback): undefined` | Enqueues the callback on the microtask queue (end of the current turn) |
| `setImmediate` | `setImmediate(callback): undefined` | Runs on the next loop turn, after queued microtasks |

The shipped timers example pins the mental model: an async function runs synchronously until its first real `await`; a cancelled `setTimeout` never fires and does not hold the loop open; a second `setTimeout(..., 0)` fires while the loop is alive; the process stays up while pending timer work remains, so a `sleep`-driven countdown always finishes before exit.

## `EventEmitter`: the untyped bus

`EventEmitter` is a language builtin — construct with `new EventEmitter()`, no import. The untyped form's members:

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `on` | `on(event: string, listener): undefined` | Registers `listener`; fires on every matching `emit` |
| `once` | `once(event: string, listener): undefined` | Fires at most once, then is removed |
| `off` | `off(event: string, listener): undefined` | Removes that exact listener registration |
| `emit` | `emit(event: string, ...args): undefined` | Calls every listener for `event`, in registration order |
| `onAny` / `offAny` | wildcard listener registration/removal | Only legal on an index-signature-typed bus (below) |
| `isValidEventName` | `isValidEventName(name: string): boolean` | True when `name` is declared (or any name, with an index signature); narrows `name` in the guarded branch |

Listener identity is by registration: two inline arrows are two different listeners, so `off("go", () => { ... })` never removes an earlier `on("go", () => { ... })` with a *different* arrow. Keep a named reference to the listener intended for removal. An emit carries a list of values (up to eight); a listener takes the parameters it declares — extra emissions are ignored, missing ones arrive as `undefined`.

```ts
import console from "std/console";

const bus = new EventEmitter();
bus.on("go", (a: string, b: number) => {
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
  id: number;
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

- The event name must be a literal, a literal-typed variable, an all-literal union, or the map must declare an index signature (`[name: string]: (m: Msg) => undefined`), which accepts any dynamic name. Unknown names are `CP3305`; a wrong payload count is `CP3403`; a shape mismatch is `CP3401`.
- Listener parameters are contextually typed from the map (`(m) => ...` sees `Msg`); annotations on the listener must agree with the map, and a handler may not declare more parameters than the map provides.
- A dynamic name on a member-only map is rejected at the `emit` site ("the Events map has concrete event names"); guard with `if (bus.isValidEventName(name))` — the guarded branch narrows `name` — or wrap the emit in `try`/`catch`.
- The wildcard pair `onAny`/`offAny` is legal **only** on an index-signature map (on a member-only map every event is named, so a wildcard could never fire). `isValidEventName` returns `boolean` for dynamic names and narrows its argument in the true branch.

## `parallel`: real threads, checked captures

`parallel` is ambient for CPU-bound work split across native threads. Its closures are **synchronous by contract**: they cannot be `async` (`CP3912` — pool threads have no event loop), `parallel.run` closures take no parameters and may not be generic, and all `run` closures must return the same kind (`CP3904`). The checker rejects writes to captured state (`CP3902`) and unsynchronized shared or indexed mutation of captured state (`CP3901`); indexed writes through the loop's own index are the blessed exception. Unknown members are `CP3305`, arity mismatches `CP3403`, a missing or ill-typed range `CP3401`.

```ts
import console from "std/console";

parallel.for(0..3, (i) => {
  console.log(`i=${i}`);
});

const sum = parallel.reduce(0..5, 0, (acc: number, i: number) => acc + i);
console.log(`${sum}`);
```

Expected output (the `parallel.for` lines may interleave across threads; the sum is exact):

```text
i=0
i=1
i=2
10
```

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `parallel.for` | `for(range, body: (i) => undefined)` | Runs `body(i)` for each `i` in the half-open range; `i` is `number` in typescript mode (`isize` in native mode) |
| `parallel.reduce` | `reduce(range, initial, body: (acc, i) => U): U` | Folds the range into one value; `acc` starts at `initial`'s (widened) kind; the first argument must be a `start..end` range |
| `parallel.run` | `run(...closures: (() => T)[]): T[]` | Runs each nullary closure and yields their results, in argument order |

Prefer returning a reduction over mutating shared state, read captured `const`s without restriction (borrowing for the synchronous call is safe), and measure before assuming a speedup. The underlying machinery (capture analysis, pool behaviour) is covered in [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises).

## Recap

- Timers are ambient `number`-handle functions over the event loop; `sleep` is the awaitable one, cleared timers do not hold the process open.
- `EventEmitter` works untyped, and fully checked with `EventEmitter<Events>` (names `CP3305`, payloads `CP3401`, counts `CP3403`, wildcard only with an index signature).
- `parallel.for/reduce/run` run synchronous closures on pool threads over half-open ranges; the checker refuses races (`CP3901`/`CP3902`), async closures (`CP3912`), and mixed `run` result kinds (`CP3904`).

Next lesson: [Import-free constructors](./04-import-free-constructors.md).
