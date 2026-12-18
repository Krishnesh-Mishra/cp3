---
title: "Promise Chaining: then, catch, and finally"
---
## What this lesson covers

`await` is one way to consume a promise. The instance methods are the other way: `then` runs a handler with the fulfilled value and returns a new promise, `catch` (also spelled `catchError`) runs a handler with the rejection, and `finally` runs a handler with no argument and passes the original outcome through. This lesson covers chaining and adoption with `then`, the two spellings of the catch operation, why `try` and `catch` around `await` does the same job, and why an unhandled rejection is fatal.

## The words in plain language

- A **handler** is the function passed to `then`, `catch`, `catchError`, or `finally`. Handlers are checked against the kind of the promise they sit on.
- A **chain** is a sequence of `then` calls. Each call returns a new promise for the next step.
- The **rejection reason** is the value a rejected promise carries. It is always an `Error` value.
- A **pass-through** is what `finally` does: it runs its handler, then delivers the original outcome unchanged.
- An **unhandled rejection** is a rejected promise with no `await` and no catch handler attached. It is fatal when the event loop drains.

## then: chaining, and adopting a returned promise

`then(onFulfilled)` runs its handler with the fulfilled value and returns a **new** promise for the handler result. The original promise is not changed by attaching a handler. If the handler returns a promise, the new promise adopts that promise and follows its settlement.

```ts
import console from "std/console";

let doubled = Promise.resolve(2).then((v) => v + 1).then((v) => v * 10);
console.log(`${await doubled}`);

let adopted = Promise.resolve(1).then(() => Promise.resolve(4));
console.log(`${await adopted}`);
```

Expected output:

```text
30
4
```

1. The first `then` handler receives `2` and returns `3`. Its new promise carries `3`.
2. The second `then` handler receives `3` and returns `30`. Awaiting the chain unwraps `30`.
3. In the second chain the handler returns `Promise.resolve(4)`. The new promise adopts it, so awaiting gives the plain value `4`, not a promise.

## catch and catchError: two spellings, one operation

`catch(onRejected)` and `catchError(onRejected)` are two spellings of the same operation: run the handler with the failure instead of propagating it. The rejection reason is always an `Error`, so the handler can read `e.message` directly.

`try` and `catch` around `await` reaches the same place by a different route: `await` turns a rejection back into a throw at the `await` site, and the surrounding `catch` clause handles it. See [Errors](/language/11-error-handling/01-throwing-and-catching-errors) for the throw rules behind this.

```ts
import console from "std/console";

async function viaCatch(): Promise<undefined> {
  await Promise.reject(new Error("boom")).catch((e) => {
    console.log(`catch: ${e.message}`);
  });
}

async function viaCatchError(): Promise<undefined> {
  await Promise.reject(new Error("boom")).catchError((e) => {
    console.log(`catchError: ${e.message}`);
  });
}

async function viaAwait(): Promise<undefined> {
  try {
    await Promise.reject(new Error("boom"));
  } catch (e) {
    console.log(`await: ${e.message}`);
  }
}

await viaCatch();
await viaCatchError();
await viaAwait();
```

Expected output:

```text
catch: boom
catchError: boom
await: boom
```

1. `viaCatch` attaches a `catch` handler. The handler runs with the `Error` reason, and the `await` completes normally afterwards.
2. `viaCatchError` does the same job with the other spelling. Use whichever spelling your codebase uses; they are the same operation.
3. `viaAwait` has no handler method at all. The rejection becomes a throw at the `await`, and the `try` and `catch` around it handle the same `Error`.

## finally: no argument, original outcome passes through

`finally(onFinally)` takes a handler with **no arguments**. It runs whether the promise fulfilled or rejected, and then the original outcome passes along unchanged: a fulfilled value stays fulfilled with that value, and a rejection stays rejected with that `Error`.

```ts
import console from "std/console";

let ok = Promise.resolve(5).finally(() => {
  console.log("finally runs");
});
console.log(`${await ok}`);

try {
  await Promise.reject(new Error("bad")).finally(() => {
    console.log("finally runs again");
  });
} catch (e) {
  console.log(`still bad: ${e.message}`);
}
```

Expected output:

```text
finally runs
5
finally runs again
still bad: bad
```

1. The `finally` handler runs first, with no argument to read.
2. The fulfilled value `5` passes through unchanged, and the `await` unwraps it.
3. On the rejected path the handler runs again, but the original rejection passes through: the `await` still raises `Error("bad")`, caught by the surrounding `try` and `catch`.

## Rules, stated plainly

- **`then` returns a new promise every time.** Chaining builds a new promise per step, and a handler that returns a promise is adopted by the new promise.
- **`catch` and `catchError` are the same operation.** Pick one spelling and use it consistently.
- **`finally` handlers take no argument and do not replace the outcome.** The original fulfilment or rejection passes through unchanged.
- **The rejection reason is always an `Error`.** Only `Error` values flow into the rejection path, so `e.message` and `e.name` are available with no narrowing.
- **Every failure must be handled.** Use `.catch` or `.catchError`, or `try` and `catch` around the corresponding `await`. A promise that fails with no handler attached is fatal: when the event loop drains, the program aborts.

## Common pitfalls

- **Expecting `finally` to handle a rejection.** It does not. The rejection passes through `finally` unchanged, so a `catch` or a `try` and `catch` is still needed. `finally` alone leaves the rejection unhandled, and that is fatal at drain.
- **Rejecting with a plain value.** Rejection reasons are `Error` values at run time. Pass `new Error("...")` or a subclass, the same values `throw` accepts.
- **Attaching a handler and forgetting the chain.** `then` and `catch` return new promises. Awaiting or handling the returned promise is what observes the handler result in this lesson.
- **Catching and discarding.** If nothing changes in the handler, the failure has just been hidden. Handle failures where you recover, translate, or clean up.

## Recap

- `then` runs its handler with the value, returns a new promise, and adopts a promise returned by the handler.
- `catch` and `catchError` are two spellings of one operation. `try` and `catch` around `await` handles the same rejection, because `await` raises it at the `await` site.
- `finally` takes no argument, runs on either outcome, and passes the original outcome through unchanged.
- The rejection reason is always an `Error`, and an unhandled rejection is fatal when the loop drains.

Next lesson: [Waiting for Multiple Promises](/language/13-async-programming/promises/04-waiting-for-multiple-promises).
