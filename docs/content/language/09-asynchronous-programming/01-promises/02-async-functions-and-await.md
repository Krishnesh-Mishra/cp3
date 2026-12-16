---
title: Async functions and await, in depth
---
## What this lesson covers

[Async functions](../../02-functions/01-functions-and-closures/05-async-functions.md) introduced `async`, `await`, top-level `await`, and return adoption. This lesson builds on that foundation: an async call starts eagerly and runs synchronously to its first `await`, every `await` yields to a queued microtask continuation, and returning a promise adopts it instead of wrapping it twice. It also pins the two diagnostics around `await` placement and the `Promise<undefined>` spelling, and why async does not mean a thread.

## The words in plain language

- An **eager start** means calling an async function begins executing it immediately, up to its first `await`.
- To **yield** at `await` means the function pauses and returns control to its caller, even when the awaited promise is already settled.
- A **microtask continuation** is the queued code that runs after the `await`: the rest of the function, resumed when the event loop reaches it.
- **Top-level await** is `await` written directly in module code, outside any function. The module behaves like an async context there.
- The **unwrapped kind** is the `T` in `Promise<T>`: what the body returns and what `await` gives back.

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

In short: **`await` always yields**. "Caller continues before callee resumes" is the normal, correct ordering.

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
- **`await` always yields.** The continuation is queued as a microtask, even for already settled promises. This is the ordering pinned in the first example.
- **`await` only in async functions or at the top level.** In a plain function it is error `CP3506`.
- **Awaiting a non-promise passes the value through.** `await 5` is `5`; awaiting never errors merely because the operand was not a promise.
- **Return checking uses the unwrapped kind.** In `async function f(): Promise<C>`, `return c;` and `return promiseOfC;` (adoption) are both accepted, and the adopted kind must match `C`. The bare spelling `async function f(): C` is tolerated as `Promise<C>`, but prefer the explicit `Promise<T>` spelling.

## Async is not a thread

Nothing here spawns an operating-system thread per call. There is one event loop per thread, and an async function pauses on that loop at each `await` while other work keeps running. Pausable is not parallel: CPU-heavy work belongs in the explicit parallel tools, not in an `async` function.

## Common pitfalls

- **Awaiting in a non-async function.** That is `CP3506`. Either mark the function `async` (its callers then handle a promise) or move the `await` to the top level.
- **Expecting the callee to finish before the caller continues.** The caller always gets the next turn first after a callee hits `await`. The pinned output above is correct behaviour, not a race.
- **Writing `Promise<void>`.** That spelling is refused (`CP3420`). Write `Promise<undefined>` when the function carries no value.
- **Assuming async means faster or parallel.** It means pausable on one event loop. It does not split work across threads.

## Recap

- An async call starts eagerly and runs synchronously to its first `await`.
- `await` always yields to a queued microtask continuation, even for settled promises and at the top level.
- `await` is legal in async functions and at module top level only (`CP3506` otherwise); awaiting plain values passes them through.
- Returning a promise from an async function adopts it, with no double wrap. Write `Promise<undefined>`, not `Promise<void>` (`CP3420`).

Next lesson: [then, catch, and finally](./03-then-catch-and-finally.md).
