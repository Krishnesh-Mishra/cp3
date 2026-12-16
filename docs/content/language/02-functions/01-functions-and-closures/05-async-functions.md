---
title: Async functions
---
## What this lesson covers

Some work cannot finish now: reading a line of input, waiting out a timer, answering a network request. An **async** function starts such work, hands back a **promise** ("a result is coming"), and pauses itself at each `await` until the awaited work settles — without freezing the rest of the program. This lesson teaches the foundations: what `async`/`await` mean, where `await` is legal, what it does to plain values, and the ordering behaviour pinned below. Promise combinators and timers are taught in depth in [Asynchronous programming](../../09-asynchronous-programming/index.md); the promise statics are also listed in [Global builtins](../../99-global-builtins/02-objects-promises-and-errors.md), and the event-loop machinery is in [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises).

## The words in plain language

- A **promise** is a handle for a future result: `Promise<T>` means "a `T` is coming". It settles exactly once — **fulfilled** with a `T`, or **rejected** with an error.
- An **`async` function** always returns a promise to its caller. Its annotation names the *unwrapped* value: `async function f(): Promise<f64>` — the body's `return` statements produce plain `f64`s, and calling `f()` yields a `Promise<f64>`.
- **`await`** pauses the enclosing async function until the awaited promise settles, then resumes with its value. Pausing is per-function: other work (timers, other promises, the main program) keeps running.
- **Top-level await**: `await` is also legal directly in module top-level code, outside any function — the module itself behaves like an async context there.
- To **adopt** a promise is for an async function's `return` to hand back a promise directly: the outer promise then follows the inner one's settlement instead of wrapping it twice.

## The core pattern, combined

```ts
import console from "std/console";

async function g(): Promise<f64> {
  return 7;
}

let f = async (): Promise<f64> => {
  let v = await g();
  return v + 1;
};

console.log(`${await f()}`);
```

Expected output:

```text
8
```

1. `g` is `async` and annotated `Promise<f64>`; its body returns the plain value `7`. Calling `g()` would yield a `Promise<f64>`.
2. The async *arrow* `f` awaits `g()`'s promise, receives `7`, and returns `8`. Calling `f()` yields `Promise<f64>`.
3. The top-level `await f()` runs in module scope (legal there) and unwraps `8` for printing.

Variants that all work the same way (each pinned by the suite): an async arrow with an *expression* body (`async (): Promise<f64> => 1`), an async class method (`async greet(): Promise<undefined> { ... }`, in the values chapter), and nested awaits (`await outer()` where `outer` awaits `inner()`).

## Ordering behaviour

```ts
import console from "std/console";

async function f(): Promise<undefined> {
  await Promise.resolve(1);
  console.log("callee");
}

f();
console.log("caller");
```

Expected output:

```text
caller
callee
```

Why "caller" prints first:

1. Calling `f()` starts it immediately and runs it *synchronously until its first await*.
2. At `await Promise.resolve(1)`, `f` pauses and returns control to the caller — even though the promise is already settled, the *continuation* (the code after `await`) is queued as a microtask, never run inline.
3. The main program prints `"caller"`, and only then does the queued continuation resume and print `"callee"`.

In other words: **`await` always yields**, even for already-settled promises. The natural expectation — "call f, see callee, then caller" — is wrong in every async system; CP3 documents the actual ordering by pinning the output. Use `.then(...)` callbacks to observe the same ordering from outside (the Promise page shows the shapes).

## Rules, stated plainly

- **`await` only in `async` functions or at the top level.** Await inside a plain function is error `CP3506` ("'await' is only allowed in an async function or at the top level").
- **Awaiting a non-promise passes the value through.** `await 5` is `5`. Awaiting never errors merely because the operand was not a promise — a common convenience when values arrive from mixed sources.
- **Return checking uses the unwrapped kind.** In `async function f(): Promise<C>`, `return someC;` is the normal shape, and `return parts.promise;` (adopting a `Promise<C>`) is equally accepted — the adopted value kind must match `C`. `return await somePromise;` also type-checks against the unwrapped kind, exactly as ordinary return coercions do.
- **Bare-value annotations are tolerated.** `async function f(): T` behaves like `Promise<T>`: the checker wraps the result kind for callers. Prefer the explicit `Promise<T>` spelling in new code — it says what callers receive.
- **Async is not a thread.** Nothing here spawns an operating-system thread per call; the result and continuation are scheduled through the runtime's event loop. (CPU-parallel work is a different, explicit tool — `parallel.*`, taught in [Parallel work](../../09-asynchronous-programming/04-parallel/index.md).)

## Related lessons

- **Timers as promises**: `await sleep(ms)` suspends the current async context for a duration — [Waiting with timers](../../09-asynchronous-programming/02-timers/index.md) teaches `sleep`, `setTimeout`, and friends, and the examples program (timers demo) shows a countdown printing `tick 3`, `tick 2`, `tick 1`, `liftoff`.
- **Combining promises**: `Promise.all` / `race` / `any` / `allSettled` / `withResolvers` — [Waiting for many things at once](../../09-asynchronous-programming/01-promises/04-waiting-for-many-things.md).
- **Failures**: a throw after an `await` rejects the function's promise; `try`/`catch` around `await` catches rejections; unhandled rejections fail the program. Error handling itself is in [Errors](/language/06-modules-and-errors/02-errors).
- **Workers and threads**: separate execution through the `Worker` constructor — see [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises). Do not confuse "async" (one event loop, pausable functions) with "parallel" (several threads, synchronous calls).

## Common pitfalls

- **Awaiting in a non-async function.** `CP3506`. Either mark the function `async` (and its callers handle a promise) or move the await to the top level.
- **Expecting the callee to finish before the caller continues.** `await` always yields to the queue; "caller" before "callee" is normal — see the pinned example above.
- **Returning a wrapped promise twice.** `return await p;` and `return p;` both land on the unwrapped kind in an async function; use the direct adoption (`return p;`) where adoption is intended.
- **Annotating `void` inside the promise.** `Promise<void>`'s spelling is refused (`CP3420`); write `Promise<undefined>`.
- **Assuming async means faster or parallel.** It means *pausable*, on one event loop. CPU work belongs in `parallel.*` or a worker.

## Recap

- `async` function → `Promise<T>` to callers, plain `T` returns inside. `await` unwraps, pausing only the current async function.
- `await` is legal in async functions and at module top level only (`CP3506` otherwise); awaiting plain values passes them through.
- `await` always yields (continuations are queued) — caller-before-callee output is correct behaviour, pinned by tests.
- Returning a promise from an async function adopts it; `async f(): T` is tolerated as `Promise<T>` but `Promise<T>` is the clear spelling.

Next lesson: [`this` and method values](./06-this-and-methods.md).
