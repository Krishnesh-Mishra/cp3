---
title: What Is a Promise?
---
## What this lesson covers

A `Promise<T>` is a handle for a `T` that is not ready yet. It starts out waiting, then settles exactly once: either fulfilled with a `T`, or rejected with an `Error`. This lesson covers the states, already settled promises from `Promise.resolve` and `Promise.reject`, building a promise by hand with `new Promise<T>(executor)`, and bridging callback style code with `Promise.withResolvers<T>()`. The basic `async` and `await` shapes are in [Async Functions and await](/language/13-async-programming/promises/02-async-functions-and-await).

## The words in plain language

- A **waiting promise** has not settled yet. Its result is still to come.
- To **settle** is to reach a final outcome. Settling happens exactly once per promise.
- **Fulfilled** means the promise succeeded and carries a value of type `T`.
- **Rejected** means the promise failed and carries an `Error` as its reason.
- An **executor** is the function passed to `new Promise<T>(...)`. It runs right away and receives `resolve` and `reject` functions.
- To **adopt** a promise is to let an outer promise follow an inner promise, rather than wrapping it again.

## Already settled promises

`Promise.resolve(value)` builds a promise that is already fulfilled, carrying a value of the argument kind. With no argument it resolves `undefined`. `Promise.reject(error)` builds a promise that is already rejected; pass an `Error` as the reason. Passing an existing promise to `Promise.resolve` returns that same promise unchanged.

```ts
import console from "std/console";

let p = Promise.resolve(7);
console.log(`${await p}`);
console.log(`${await Promise.resolve(p)}`);

let nothing = await Promise.resolve();
if (nothing === undefined) {
  console.log("no value");
}

try {
  await Promise.reject(new Error("already bad"));
} catch (e) {
  console.log(`caught: ${e.message}`);
}
```

Expected output:

```text
7
7
no value
caught: already bad
```

1. `await p` unwraps the already fulfilled promise and gives `7`.
2. `Promise.resolve(p)` passes the existing promise through unchanged, so awaiting it still gives `7`.
3. `Promise.resolve()` with no argument resolves `undefined`, and the comparison confirms it.
4. `Promise.reject(new Error("already bad"))` is already rejected, so the top-level `await` raises its `Error` and the `catch` block handles it. Error handling rules are in [Errors](/language/11-error-handling/01-throwing-and-catching-errors).

## Building a promise by hand: settle once

Hand building uses the constructor: `new Promise<T>(executor)`. The executor runs immediately, during the `new` call, and receives `resolve` and `reject`. Call `resolve(value)` when the work finishes and `reject(error)` when it fails. Because a promise settles exactly once, the first of these calls decides the outcome.

```ts
import console from "std/console";

let calls = 0;
let p = new Promise<f64>((resolve, reject) => {
  calls = calls + 1;
  console.log(`executor: ${calls}`);
  resolve(7);
  resolve(9);
  reject(new Error("too late"));
});
console.log("after new Promise");
console.log(`${await p}`);
```

Expected output:

```text
executor: 1
after new Promise
7
```

1. The executor runs right away, before the log line after the `new Promise` call. Creating the promise starts the work; awaiting it later only observes the outcome.
2. `resolve(7)` settles the promise as fulfilled with `7`.
3. The later `resolve(9)` and `reject(...)` calls come after settlement, so they do not change the outcome. The awaited value is still `7`.

## Rejecting by hand, and bridging with Promise.withResolvers

Call `reject(error)` in an executor to settle the promise as rejected. The rejection is handled if code in the same turn attaches an `await` inside `try` and `catch`, or a `catch` handler, before the event loop drains.

`Promise.withResolvers<T>()` returns a promise beside its `resolve` and `reject` functions, for bridging callback style code into promise style code. Always supply `<T>`; omitting it leaves the carried kind unresolved.

```ts
import console from "std/console";

let failing = new Promise<f64>((resolve, reject) => {
  reject(new Error("no answer"));
});
try {
  await failing;
} catch (e) {
  console.log(`caught: ${e.message}`);
}

let parts = Promise.withResolvers<f64>();
parts.resolve(42);
console.log(`${await parts.promise}`);
```

Expected output:

```text
caught: no answer
42
```

1. The executor rejects `failing` during creation. The `try` block below is reached in the same turn, the rejected `await` raises the `Error`, and `catch` handles it.
2. `parts` holds the promise and its controllers together. Calling `parts.resolve(42)` fulfills `parts.promise`, and the `await` unwraps `42`. A callback style API can hold `resolve` or `reject` and call it when its result arrives.

## Rules, stated plainly

- **Settle once.** The first settlement wins. Later `resolve` or `reject` calls do not change the outcome.
- **The executor runs immediately.** Work placed in the executor starts during `new Promise<T>(...)`, not when somebody awaits the promise.
- **Passing a promise to `Promise.resolve` changes nothing.** The same promise comes back, so there is no double wrap.
- **Rejection reasons are `Error` values.** Pass `new Error("...")` or a subclass to `reject`, the same values that `throw` accepts.

## Common pitfalls

- **Expecting the executor to wait for `await`.** It runs at creation time, as the log order above pins.
- **Calling `resolve` and then `reject` expecting failure.** The first call settled the promise; the second call has no effect on the outcome.
- **Omitting `<T>` in `Promise.withResolvers`.** The carried kind is left unresolved instead of being the kind you meant.
- **Leaving a rejection unhandled.** Attach an `await` in `try` and `catch`, or a `catch` handler, in the same turn. An unhandled rejection is fatal when the event loop drains; lesson 3 covers the handler forms.

## Recap

- A promise is waiting, then settles exactly once: fulfilled with a `T`, or rejected with an `Error`.
- `Promise.resolve(v)` is already fulfilled, `Promise.resolve()` resolves `undefined`, `Promise.reject(error)` is already rejected, and `Promise.resolve(existing)` returns the same promise.
- `new Promise<T>(executor)` runs the executor right away; its `resolve` and `reject` functions settle the promise.
- `Promise.withResolvers<T>()` hands you the same pair beside the promise, for bridging callbacks.

Next lesson: [Async Functions and await](/language/13-async-programming/promises/02-async-functions-and-await).
