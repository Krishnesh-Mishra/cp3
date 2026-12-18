---
title: Waiting for Multiple Promises
---
## What this lesson covers

The `Promise` statics `all`, `race`, `any`, and `allSettled` take a list of promises and combine them into one promise. Plain values in the list count as already settled promises, including mixed lists such as `[1, Promise.resolve(2), 3]`. This lesson covers what each combinator waits for, what it fulfills with, and what happens when inputs fail, with runnable examples and guidance on choosing between them. Lookup shapes are in the [Promise API reference](/api-reference/language-apis/promise) and [The Object Built-in](/language/05-values-and-objects/objects/09-the-object-builtin).

## The words in plain language

- A **combinator** is a `Promise` static that takes a list of promises and returns one promise for the combined result.
- **Input order** means the order promises appear in the list, as opposed to the order they finish in.
- An **`AggregateError`** is an `Error` subclass that bundles failures. It is the rejection reason when `Promise.any` finds no success.
- A **settled record** is one entry of an `allSettled` result: a small record with `ok`, `value`, and `reason` fields saying how that input did.

## Comparison table

| Combinator | Waits for | Fulfills with | Failure behaviour |
| --- | --- | --- | --- |
| `Promise.all` | Every input | Every value, in input order | Rejects with the first rejection; one failure fails the whole result |
| `Promise.race` | The first input to settle, either way | Whatever that input fulfilled with | Rejects if the first settled input rejected |
| `Promise.any` | The first fulfilled input | That first success value | Rejects with an `AggregateError` if every input rejects, or the list is empty |
| `Promise.allSettled` | Every input | One record per input: `{ ok, value, reason }` | Never rejects because an input rejected; always fulfills |

Choose `all` when every value is required. Choose `race` when the first outcome in time is the answer, success or failure. Choose `any` when failures are acceptable until one success arrives. Choose `allSettled` when each outcome is data you need to inspect.

## Promise.all: every value, in input order

`Promise.all(list)` fulfills with every value in the order the inputs were listed. Plain values in the list count as already fulfilled promises. The first rejection rejects the whole result instead, and no list of values is delivered.

```ts
import console from "std/console";

async function fail(): Promise<f64> { throw new Error("bad"); }

let values = await Promise.all([1, Promise.resolve(2), 3]);
console.log(values.join(","));

try {
  await Promise.all([Promise.resolve(1), fail(), Promise.resolve(3)]);
} catch (e) {
  console.log(`all failed: ${e.message}`);
}
```

Expected output:

```text
1,2,3
all failed: bad
```

1. The plain values `1` and `3` count as already settled promises. The result list arrives in input order: `1`, `2`, `3`.
2. In the second call, `fail()` rejects. That one rejection fails the whole `all` result, the `await` raises its `Error`, and `catch` handles it.

## Promise.race: first to settle, either way

`Promise.race(list)` settles with whichever input settles first in time, fulfilled or rejected. List order does not decide the winner; settle time does. `Promise.withResolvers<T>()` from lesson 1 makes the timing explicit here.

```ts
import console from "std/console";

let fast = Promise.withResolvers<f64>();
let slow = Promise.withResolvers<f64>();
let winner = Promise.race([slow.promise, fast.promise]);
fast.resolve(2);
slow.resolve(1);
console.log(`${await winner}`);
```

Expected output:

```text
2
```

1. `slow.promise` is listed first, but listing is not settling.
2. `fast.resolve(2)` settles first in time, so the race fulfills with `2`. The later `slow.resolve(1)` does not change the settled race.

## Promise.any: first success wins

`Promise.any(list)` fulfills with the first fulfilled value. Early failures do not fail it; it keeps waiting for a success. Only when every input rejects does it reject, with an `AggregateError` holding the failures. An empty list also rejects with an `AggregateError`.

```ts
import console from "std/console";

let first = Promise.withResolvers<f64>();
let second = Promise.withResolvers<f64>();
let answer = Promise.any([first.promise, second.promise]);
first.reject(new Error("no"));
second.resolve(8);
console.log(`${await answer}`);

try {
  await Promise.any([Promise.reject(new Error("a")), Promise.reject(new Error("b"))]);
} catch (e) {
  console.log(`${e.name}`);
}
```

Expected output:

```text
8
AggregateError
```

1. `first` rejects, but `any` does not fail: `second` later fulfills with `8`, the first success, so the `await` unwraps `8`.
2. When every input rejects, `any` rejects with an `AggregateError`. The caught reason is an `Error`, and its `name` prints `AggregateError`.

## Promise.allSettled: every outcome, as data

`Promise.allSettled(list)` waits for every input and **always fulfills**. Each input gets one record with an `ok` flag plus `value` or `reason`, so failures become data to inspect instead of a thrown rejection. The `await` in this example completes even though one input rejected.

```ts
import console from "std/console";

async function fail(): Promise<f64> { throw new Error("bad"); }

let results = await Promise.allSettled([Promise.resolve(1), fail()]);
let okCount = 0;
if (results[0].ok) { okCount = okCount + 1; }
if (results[1].ok) { okCount = okCount + 1; }
console.log(`${okCount}`);
console.log("settled anyway");
```

Expected output:

```text
1
settled anyway
```

1. The `await` fulfills despite the rejected input, because `allSettled` always fulfills.
2. Counting the records with `ok` set gives `1`. The check reads the flags, so it works whichever record holds the failure.

## Common pitfalls

- **Using `all` when one failure should not lose the other results.** `all` rejects as a whole. If each outcome matters, use `allSettled` and inspect the records.
- **Expecting `race` to pick the first listed promise.** It picks the first settled in time. The example lists `slow` first and `fast` still wins.
- **Expecting `any` to fail on the first rejection.** It does not. Only an all-failure list, or an empty list, rejects `any`, with an `AggregateError`.
- **Forgetting to check `ok` flags from `allSettled`.** Nothing throws, so an unchecked failure hides in the records. Count, branch, or report on the flags.

## `Promise` statics: the complete table

`Promise` is ambient as a type (`Promise<T>`) and as a value (the statics below). Combinators take an array of promises; plain values in the array count as already-resolved promises, including mixed literals like `[1, Promise.resolve(2), 3]` (a mixed *non-literal* source is refused with a clear diagnostic). Handlers are kind-checked against the promise's value kind: `.then` receives the fulfilled value, `.catch` receives the rejection (rejection reasons are `Error` values at run time — the throw-only-`Error` law), `.finally`'s handler takes no argument.

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `Promise.resolve` | `resolve(value?): Promise<V>` | Carries the argument's kind; an existing promise passes through unchanged; no argument resolves `undefined` |
| `Promise.reject` | `reject(reason?): Promise<undefined>` | An already-rejected promise; pass an `Error` (only `Error` handles flow into the rejection path) |
| `Promise.all` | `all(list): Promise<V[]>` | Fulfilled with every value in input order; rejects with the first rejection |
| `Promise.race` | `race(list): Promise<V>` | Settles with whichever input settles first, fulfilled or rejected |
| `Promise.any` | `any(list): Promise<V>` | Fulfilled with the first fulfilled value; rejects with an `AggregateError` when every input rejected (or the list is empty) |
| `Promise.allSettled` | `allSettled(list): Promise<{ ok: bool, value: V, reason: Error }[]>` | Always fulfills; per input, a record whose `ok` flag distinguishes fulfilment from rejection |
| `Promise.withResolvers` | `withResolvers<T>(): { promise, resolve, reject }` | Returns the resolver pair beside the promise, for bridging callbacks into async code; always supply `<T>` — omitting it leaves the carried kind unresolved |

Creating promises by hand is the constructor with an executor: `new Promise<f64>((resolve, reject) => { ... })` (pinned by the suite, rejections included), taught in [What Is a Promise?](/language/13-async-programming/promises/01-what-is-a-promise).

## Recap

- `Promise.all` fulfills with every value in input order, and the first rejection fails the whole result.
- `Promise.race` takes the first settlement in time, success or failure. `Promise.any` takes the first success, and rejects with an `AggregateError` when none succeeds.
- `Promise.allSettled` always fulfills, with one `{ ok, value, reason }` record per input.
- Plain values in any list count as already settled promises.

Next lesson: [setTimeout and Clearing Timers](/language/13-async-programming/timers/01-settimeout-and-clearing-timers).
