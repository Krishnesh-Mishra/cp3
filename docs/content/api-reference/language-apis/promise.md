---
title: Promise
---
A `Promise<T>` represents a value of type `T` that is not yet available. Asynchronous operations (file access, waiting, network requests) deliver results as promises so that execution can continue while the operation is in progress.

There is one event loop per thread. Asynchronous execution is eager: calling an `async` function begins execution immediately, and `await` always suspends to a queued microtask. No import is required. The full treatment is in the [async functions chapter](/language/02-functions/01-functions-and-closures/05-async-functions.md), the [async guide](/internal-engineering/06-optimization-inventory/02-async-and-promises) and the [global builtins chapter](/language/99-global-builtins); this page is a lookup table.

## Instance members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `then` | `then(onFulfilled): Promise` | A function to run with the answer when it arrives (it may also take no arguments if the promise carries none) | `Promise` | Chains the next step. Runs the handler with the value and returns a **new** promise for its result. If the handler returns a promise, the new promise adopts that promise's settlement. |
| `catch` / `catchError` | `catch(onRejected): Promise` | A function to run with the failure when the promise fails | `Promise` | Handles a failure instead of propagating it. `catch` and `catchError` are two spellings of the same operation. The rejection reason is always an `Error` value. |
| `finally` | `finally(onFinally): Promise` | A function taking no arguments | `Promise` | Runs no matter how the promise settled — success or failure — then passes the original outcome along unchanged. |

Handler functions are checked against the value type of the promise.

## Creating promises

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Promise.resolve` | `Promise.resolve(value?): Promise<V>` | Any value (or an existing promise); the argument may be omitted | `Promise<V>` | A promise that is already settled, carrying the given value (`undefined` when no argument is given). Passing an existing promise returns that same promise unchanged. |
| `Promise.reject` | `Promise.reject(reason?): Promise<undefined>` | An `Error` describing the failure | `Promise<undefined>` | A promise that has already failed. Pass an `Error` as the reason. |
| `Promise.all` | `Promise.all(array: Promise<V>[]): Promise<V[]>` | A list of promises (plain values count as already-done promises too) | `Promise<V[]>` | Waits for **all** of them; the answers arrive in the order you listed them. The first failure fails the whole thing. |
| `Promise.race` | `Promise.race(array: Promise<V>[]): Promise<V>` | A list of promises or plain values | `Promise<V>` | Like a race: whichever settles first — success or failure — decides the result. |
| `Promise.any` | `Promise.any(array: Promise<V>[]): Promise<V>` | A list of promises or plain values | `Promise<V>` | The first **success** wins. If every one fails (or the list is empty), the result is a failed promise holding an `AggregateError` (a bundle of all the failures). |
| `Promise.allSettled` | `Promise.allSettled(array: Promise<V>[]): Promise<{ ok: boolean, value: V, reason: Error }[]>` | A list of promises or plain values | `Promise<…[]>` | Waits for all of them and always succeeds: you get one small record per input saying whether it worked (`ok`), its value, or its failure reason. |
| `Promise.withResolvers` | `Promise.withResolvers<T>(): { promise: Promise<T>, resolve: (value: T) => undefined, reject: (reason: Error) => undefined }` | Nothing; supply `<T>` to name the carried value kind | An object with a promise and its two controllers | Bridges callback-style code into promise-style code. Omitting `<T>` leaves the carried kind unresolved (`unknown`) rather than failing. |
| `new Promise<T>(executor)` | `new Promise<T>(executor): Promise<T>` | A function that runs right away and receives `resolve` and `reject` functions | `Promise<T>` | Builds a promise by hand: call `resolve(value)` when the work finishes, `reject(error)` when it fails. For a promise carrying nothing, `resolve` takes no argument. |

Mixed lists are accepted: `[1, Promise.resolve(2), 3]` treats the plain numbers as already-settled promises. `await` on a non-promise yields that value unchanged.

## How results flow

- **Returning a promise adopts it.** If an `async` function returns a promise, the caller waits for *that* promise; the result is never a promise-of-a-promise. `await p` unwraps likewise, and a `.then` handler returning a promise flattens the same way.
- **`for await` unwraps each item.** `for await (const x of xs)` binds the *awaited* value of each item (a promise of nothing becomes `undefined`); anything else is its own value. It is the ordinary loop, not an async-iterator protocol. Legal inside `async` functions and at the top level. See [for…of and for await](/language/03-control-flow/01-conditions-and-loops/02-loops/03-for-of-and-for-await).

## Unhandled failures

A promise that fails with no handler attached is **fatal**: when the event loop drains, the program aborts. Every failure must be handled with `.catch`/`.catchError`, or with `try`/`catch` around the corresponding `await`.

## Related pages

- [Async guide](/internal-engineering/06-optimization-inventory/02-async-and-promises) — the event loop, microtasks and how waiting works
- [Global functions](./global-functions.md) — `sleep`, `setTimeout`, `queueMicrotask`
- [Errors](/language/06-modules-and-errors/02-errors)
