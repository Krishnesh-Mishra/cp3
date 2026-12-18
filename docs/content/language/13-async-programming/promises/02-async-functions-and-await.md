---
title: Async Functions and await
---
## What this lesson covers

Some work cannot finish now: reading a line of input, waiting out a timer, answering a network request. An **async** function starts such work, hands back a **promise** ("a result is coming"), and pauses itself at each `await` until the awaited work settles — without freezing the rest of the program.

This lesson teaches the whole foundation in one place: what `async`/`await` mean, the eager-start rule, why `await` always yields, where `await` is legal (including the top level), what it does to plain values, and return adoption. Promise combinators are taught in [Waiting for Multiple Promises](/language/13-async-programming/promises/04-waiting-for-multiple-promises), timers in [setTimeout and Clearing Timers](/language/13-async-programming/timers/01-settimeout-and-clearing-timers) onward, and error handling in [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors).

## The words in plain language

- A **promise** is a handle for a future result: `Promise<T>` means "a `T` is coming". It settles exactly once — **fulfilled** with a `T`, or **rejected** with an error.
- An **`async` function** always returns a promise to its caller. Its annotation names the *unwrapped* value: `async function f(): Promise<f64>` — the body's `return` statements produce plain `f64`s, and calling `f()` yields a `Promise<f64>`. The `T` in `Promise<T>` is the **unwrapped kind**: what the body returns and what `await` gives back.
- **`await`** pauses the enclosing async function until the awaited promise settles, then resumes with its value. Pausing is per-function: other work (timers, other promises, the main program) keeps running.
- An **eager start** means calling an async function begins executing it immediately, up to its first `await`.
- To **yield** at `await` means the function pauses and returns control to its caller, even when the awaited promise is already settled. The queued code that runs after the `await` is a **microtask continuation**.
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

Variants that all work the same way (each pinned by the suite): an async arrow with an *expression* body (`async (): Promise<f64> => 1`), an async class method (`async greet(): Promise<undefined> { ... }`, in the objects chapter), and nested awaits (`await outer()` where `outer` awaits `inner()`).

## Eager start, then a yield at await

```ts
import console from "std/console";

async function work(): Promise<f64> {
  console.log("work starts");
  await Promise.resolve(1);
  console.log("work resumes");
  return 7;
}

console.log("before call");
let p = work();
console.log("after call");
console.log(`${await p}`);
```

Expected output:

```text
before call
work starts
after call
work resumes
7
```

1. Calling `work()` starts it eagerly: "work starts" prints during the call, before "after call".
2. At `await Promise.resolve(1)`, `work` pauses and hands control back to the caller, even though the promise is already settled. The continuation after the `await` is queued as a microtask, never run inline.
3. The caller prints "after call" and reaches its own top-level `await p`, which pauses the module.
4. The queued continuation resumes, prints "work resumes", and returns `7`.
5. The top-level `await` unwraps `7` for printing.

In short: **`await` always yields**. The natural expectation — "call f, see the callee finish, then the caller continues" — is wrong in every async system; CP3 documents the actual ordering by pinning the output. The smallest form of the same rule:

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

Calling `f()` starts it immediately and runs it *synchronously until its first await*. At `await Promise.resolve(1)`, `f` pauses and returns control to the caller — even though the promise is already settled, the continuation (the code after `await`) is queued as a microtask, never run inline. The main program prints `"caller"`, and only then does the queued continuation resume and print `"callee"`.

## Top-level await, and awaiting plain values

`await` is legal at module top level, outside any function. Awaiting a value that is not a promise passes the value through unchanged, so `await 5` is `5`.

```ts
import console from "std/console";

console.log(`${await 5}`);
console.log(`${await Promise.resolve(6)}`);
```

Expected output:

```text
5
6
```

1. The first line is a top-level `await` of a plain value. It prints `5` unchanged.
2. The second line is a top-level `await` of a promise. It unwraps `6`.

## Return adoption: no double wrap

An async function body returns plain values of the unwrapped kind. Returning a promise from the body adopts that promise: the outer promise follows the inner settlement, and callers never see a promise of a promise.

```ts
import console from "std/console";

async function inner(): Promise<f64> {
  return 3;
}

async function outer(): Promise<f64> {
  return inner();
}

console.log(`${await outer()}`);
```

Expected output:

```text
3
```

1. `inner` returns the plain value `3` inside its body, so calling it yields a `Promise<f64>`.
2. `outer` returns that promise directly. The outer promise adopts it instead of wrapping it in another `Promise<f64>`.
3. Awaiting `outer()` gives `3`, the unwrapped kind.

## Rules, stated plainly

- **Eager start.** Calling an async function runs it synchronously until its first `await`. Code before the first `await` has already happened when the call returns.
- **`await` always yields.** The continuation is queued as a microtask, even for already settled promises and at the top level. "Caller continues before callee resumes" is the normal, correct ordering.
- **`await` only in `async` functions or at the top level.** Await inside a plain function is error `CP3506` ("'await' is only allowed in an async function or at the top level").
- **Awaiting a non-promise passes the value through.** `await 5` is `5`; awaiting never errors merely because the operand was not a promise — a common convenience when values arrive from mixed sources.
- **Return checking uses the unwrapped kind.** In `async function f(): Promise<C>`, `return someC;` is the normal shape, and `return parts.promise;` (adopting a `Promise<C>`) is equally accepted — the adopted value kind must match `C`. `return await somePromise;` also type-checks against the unwrapped kind.
- **Bare-value annotations are tolerated.** `async function f(): T` behaves like `Promise<T>`: the checker wraps the result kind for callers. Prefer the explicit `Promise<T>` spelling in new code — it says what callers receive. And note `Promise<void>`'s spelling is refused (`CP3420`); write `Promise<undefined>`.
- **Async is not a thread.** Nothing here spawns an operating-system thread per call. There is one event loop per thread, and an async function pauses on that loop at each `await` while other work keeps running. Pausable is not parallel: CPU-heavy work belongs in the explicit parallel tools (see [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads)).

## Common pitfalls

- **Awaiting in a non-async function.** `CP3506`. Either mark the function `async` (and its callers handle a promise) or move the await to the top level.
- **Expecting the callee to finish before the caller continues.** `await` always yields to the queue; "caller" before "callee" is normal — see the pinned examples above. Use `.then(...)` callbacks to observe the same ordering from outside.
- **Returning a wrapped promise twice.** `return await p;` and `return p;` both land on the unwrapped kind in an async function; use the direct adoption (`return p;`) where adoption is intended.
- **Annotating `void` inside the promise.** `Promise<void>` is refused (`CP3420`); write `Promise<undefined>`.
- **Assuming async means faster or parallel.** It means *pausable*, on one event loop. CPU work belongs in `parallel.*` or a worker.

## Related lessons

- **Timers as promises**: `await sleep(ms)` suspends the current async context for a duration — [sleep and Countdowns](/language/13-async-programming/timers/02-sleep-and-countdowns) teaches `sleep`, [setTimeout and Clearing Timers](/language/13-async-programming/timers/01-settimeout-and-clearing-timers) teaches the rest, and the examples program (timers demo) shows a countdown printing `tick 3`, `tick 2`, `tick 1`, `liftoff`.
- **Combining promises**: `Promise.all` / `race` / `any` / `allSettled` / `withResolvers` — [Waiting for Multiple Promises](/language/13-async-programming/promises/04-waiting-for-multiple-promises).
- **Failures**: a throw after an `await` rejects the function's promise; `try`/`catch` around `await` catches rejections; unhandled rejections fail the program. Error handling itself is in [Throwing and Catching Errors](/language/11-error-handling/01-throwing-and-catching-errors).
- **Workers and threads**: separate execution through the `Worker` constructor — see [Workers and Threads](/language/13-async-programming/parallel/02-workers-and-threads). Do not confuse "async" (one event loop, pausable functions) with "parallel" (several threads, synchronous calls).

## Recap

- `async` function → `Promise<T>` to callers, plain `T` returns inside. An async call starts eagerly and runs synchronously to its first `await`.
- `await` unwraps, pausing only the current async function — and it always yields: continuations are queued microtasks, even for settled promises and at the top level, so caller-before-callee output is correct behaviour.
- `await` is legal in async functions and at module top level only (`CP3506` otherwise); awaiting plain values passes them through.
- Returning a promise from an async function adopts it (no double wrap); `async f(): T` is tolerated as `Promise<T>` but `Promise<T>` is the clear spelling, and `Promise<void>` is refused (`CP3420`) — write `Promise<undefined>`.

Next lesson: [Promise Chaining: then, catch, and finally](/language/13-async-programming/promises/03-promise-chaining-then-catch-and-finally).
