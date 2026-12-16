---
title: Objects, promises, and errors
---
## What this lesson covers

Three ambient namespaces that every program meets: **`Object`** (questions and operations over statically shaped objects), **`Promise`** (the async result type and its combinators), and the **`Error` family** (the throwable classes, including `Error.captureStackTrace`), plus the deep-copy global **`structuredClone`**. Each is taught at the level a working programmer needs; the async machinery behind `Promise` was introduced in [Async functions](../02-functions/01-functions-and-closures/05-async-functions.md).

## The words in plain language

- **`Object.*`** operates on object literals and class instances *with statically known shapes*. CP3 objects have no runtime property table, so every `Object` member result is computed from the known fields — there is no reflection over unknown fields.
- A **Promise static** is a constructor/combinator on the `Promise` name: `Promise.resolve(v)` builds an already-settled promise; `Promise.all([...])` waits for a whole list.
- An **`Error` value** is the one kind of value CP3 permits throwing (subclasses included). Its fields — `message`, `name`, `stack`, `cause` — are ordinary declared members.
- **`structuredClone(v)`** returns a deep copy of `v` with `v`'s kind: primitives, text, lists, records, and class instances built from them are copied into fresh storage.

## `Object` statics: the complete verified surface

The checker recognizes exactly these fifteen members; anything else on `Object` is an unknown-member error (`CP3305` with candidates):

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `Object.keys` | `keys(o): string[]` | Field names of a statically known shape, in field order |
| `Object.values` | `values(o): V[]` | Field values; `V` is the unified field kind (optional fields contribute their `\| undefined`) |
| `Object.entries` | `entries(o): [string, V][]` | `[name, value]` pairs, in field order |
| `Object.assign` | `assign(target, ...sources)` | Copies fields from every source into the target and returns it; `null`/`undefined` sources are ignored. A *fresh literal* target gains a merged shape (later sources win per key); a *reused binding* target keeps its declared shape — adding a brand-new field to it is an error (use spread `{...t, ...u}` to build a new shape) |
| `Object.is` | `is(a, b): bool` | Same-value equality with two twists: `NaN` equals `NaN`, and `-0` is not `+0`. References compare by identity; strings/booleans by value |
| `Object.freeze` | `freeze(o): typeof o` | Marks `o` frozen (which implies sealed and non-extensible); returns `o` itself |
| `Object.seal` | `seal(o): typeof o` | Marks non-extensible and fields non-configurable; writable fields stay writable; returns `o` |
| `Object.preventExtensions` | `preventExtensions(o): typeof o` | Marks non-extensible only; returns `o` |
| `Object.isFrozen` | `isFrozen(o): bool` | True when frozen (frozen ⇒ sealed ⇒ non-extensible) |
| `Object.isSealed` | `isSealed(o): bool` | True when sealed or frozen |
| `Object.isExtensible` | `isExtensible(o): bool` | False when frozen, sealed, or prevented |
| `Object.getPrototypeOf` | `getPrototypeOf(o): null` | Always `null` — CP3 objects have no prototype chain |
| `Object.setPrototypeOf` | `setPrototypeOf(o, null)` | Only `null` is accepted as the prototype argument; returns `o` |
| `Object.fromEntries` | `fromEntries(entries): Map<string, V>` | Builds the canonical `Map<string, V>` (the `Record<string, V>` kind) from `[key, value]` pairs; keys must be strings, pairs must be pairs |
| `Object.groupBy` | `groupBy(list, keyFn): Map<string, T[]>` | Groups items by the callback's *string* key (the canonical `Record<string, T[]>`); non-string keys belong to `Map.groupBy` |

Honest limits, pinned in code and tests: freeze-family tracking follows the directly visible call form — `Object.assign(Object.freeze(o), ...)` throws a catchable error at run time ("Cannot assign to read only property of frozen object"), while the same object reached through a variable is not tracked — and freeze is never deep (nested values are unaffected). Treat the freeze family as a labelled intent with a runtime registry for the direct forms, not as a safety proof. `Record<string, V>` canonicalizes to `Map<string, V>` everywhere (see [Collections](/standard-library/12-collections)).

```ts
import console from "std/console";

const o = { a: 1, b: 2 };
console.log(Object.keys(o).join(","));
console.log(Object.values(o).join(","));
console.log(`${Object.is(NaN, NaN)} ${Object.is(0, -0)}`);
```

Expected output:

```text
a,b
1,2
true false
```

Three more members earn their keep daily. `Object.assign` with a *fresh literal* target builds a merged shape (later sources win per key); `Object.fromEntries` turns pairs into the canonical `Map` (the same value `Record<string, V>` names); `Object.groupBy` sorts a list into labelled piles by a callback's string key:

```ts
import console from "std/console";

const merged = Object.assign({}, { a: 1 }, { b: 2 });
console.log(Object.keys(merged).join(","));

const table = Object.fromEntries([["x", 10], ["y", 20]]);
console.log(`${table.get("x")}`);

const readings = [
  { kind: "temp", v: 21 },
  { kind: "temp", v: 22 },
  { kind: "hum", v: 40 },
];
const grouped = Object.groupBy(readings, (r) => r.kind);
console.log(`${grouped.get("temp")?.length}`);
```

Expected output:

```text
a,b
10
2
```

Note the shape rule from the table in action: merging into a reused binding keeps its declared shape (a brand-new field is an error -- build a new object with spread instead), while the fresh `{}` target above gains the merged shape. An empty entries list for `fromEntries` cannot infer its value kind; annotate a typed entries variable instead.

## `Promise` statics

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

Creating promises by hand is the constructor with an executor: `new Promise<f64>((resolve, reject) => { ... })` (pinned by the suite, rejections included). The promise instance surface (`.then`, `.catch`, `.finally`) and ordering rules are taught with async functions; see [Async functions](../02-functions/01-functions-and-closures/05-async-functions.md) and [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises).

## The `Error` family

Ambient classes: `Error` and its subclasses `TypeError`, `RangeError`, `SyntaxError`, `ReferenceError`, `EvalError`, `URIError`, and `AggregateError` (which additionally carries an `errors: Error[]` field). Every one offers the fields `message: string`, `name: string`, `stack: string`, `cause: Error`, a `toString()` method, and constructors taking an optional message (plus an optional options/cause argument). These are the only values `throw` accepts at the kind level — see [Errors](/language/06-modules-and-errors/02-errors).

One static belongs to this page:

```ts
Error.captureStackTrace(error, fn?)
```

Refreshes `error.stack` from its current representation. CP3 captures no JavaScript stack: `stack` is `name: message` from construction, and the captured text gains one `at <fn>` frame when the optional `fn` argument is given. The first argument must be an `Error` (kind-checked); the call returns nothing.

Pick the subclass that names the failure, and handlers can read `name` and `message` off whatever arrives:

```ts
import console from "std/console";

try {
  throw new RangeError("port out of range");
} catch (reason) {
  console.log(`${reason.name}: ${reason.message}`);
}
```

Expected output:

```text
RangeError: port out of range
```

## `structuredClone(value)`

Deep-copies the value and returns it at the argument's kind. Works on the supported value shapes — primitives, text, lists, records, class instances, and structures built from them — producing fresh storage that later mutation cannot reach back through.

## Recap

- `Object.*` is a closed fifteen-member surface over statically known shapes; unknown members are `CP3305` with candidates.
- Freeze/seal tracking is syntactic and shallow — intent, not proof.
- `Promise` statics combine ambient as values; combinators accept plain values as settled promises.
- Errors are ambient classes with `message`/`name`/`stack`/`cause`; `Error.captureStackTrace` refreshes `stack` cosmetically. `structuredClone` deep-copies at kind.

Timers, awaiting, and parallel work are taught in [Asynchronous programming](../09-asynchronous-programming/index.md). Next lesson: [Events: the EventEmitter bus](./03-timers-events-and-parallel.md).
