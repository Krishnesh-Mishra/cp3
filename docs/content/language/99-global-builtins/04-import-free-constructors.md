---
title: Import-free constructors
---
## What this lesson covers

A whole shelf of constructors is ambient — usable with `new` and as annotation spellings, no import required. This lesson lists every import-free constructor family, teaches the shapes that are unique to ambient use (the collection constructors also being importable, `Date` as a global construct), and signposts the chapters that teach each family's members. It deliberately does not re-teach member lists that live elsewhere.

## The words in plain language

- An **ambient constructor** is a class-like name the language declares itself, usable as both a value (`new Map(...)`) and a type (`let m: Map<string, f64>`).
- **Importable as well** means the same name is also exported by its standard module (`"std/collections"`), and importing it there is valid and narrows identically — source compatibility in both directions. Importing declares a user binding, which then shadows the ambient one.
- A **typed-array constructor** builds a fixed-element-kind numeric list (`Int32Array`, `Float64Array`, …) distinct from CP3's ordinary arrays.

## The collection family (ambient)

Ambient with no import, in value and annotation position alike:

```text
Map  Set  LRUCache  MultiMap  ConcurrentMap
Queue  Stack  PriorityQueue  RingBuffer  BitSet
```

```ts
import console from "std/console";

const map = new Map<string, f64>();
map.set("a", 1);
const set = new Set<string>(["x", "y"]);

console.log(`${map.get("a")} ${set.size}`);
```

Expected output:

```text
1 2
```

(`Map.get` returns the value kind or `undefined` when absent; `.size` on these collections is `usize`.)

`import { Map } from "std/collections";` remains valid and behaves identically. A collection can be a class field with a declared type, and its `entries()` pairs (`[K, V]`) are storable, iterable, and spreadable:

```ts
class Holder {
  items: Map<string, f64> = new Map<string, f64>();
}
const h = new Holder();
for (const [k, v] of h.items.entries()) {
  console.log(`${k}=${v}`);
}
```

Member lists for all ten collections (ordering, eviction, graphs of operations) live in [Collections](/standard-library/12-collections). This page's claim is only the ambient-ness — plus the `Record<string, V>` canonicalization note: the `Record` spelling *is* `Map<string, V>` (see [Objects, promises, and errors](./02-objects-promises-and-errors.md)).

## The typed-array family (ambient)

Ambient constructors, no import required:

```text
Int8Array  Uint8Array  Uint8ClampedArray  Int16Array  Uint16Array  Int32Array
Uint32Array  Float32Array  Float64Array  BigInt64Array  BigUint64Array
ArrayBuffer  SharedArrayBuffer  DataView
```

Their names also resolve as annotation types. Constructors, element kinds, bounds behaviour, `DataView` reads/writes, and sorting are taught in [Typed arrays](/standard-library/16-typed-arrays); the family's checks have their own index rules (see [Numeric rules](../07-native-types/03-numeric-rules.md)).

## `Date` as a global construct

`Date` is declared ambient as/value AND as an annotation name, and the following runs with no `std/date` import (pinned by the suite's date-gaps case):

```ts
import console from "std/console";

const d = new Date(0);
console.log(`${d.getTime}`);
const later = Date.fromISOString("2024-01-15T12:30:00.000Z");
console.log(`${Date.parse("2024-01-15T12:30:00.000Z")}`);
```

Expected output:

```text
0
1705321800000
```

(`new Date(0)` is the epoch instant; `Date.parse` returns epoch milliseconds — an `i64` timestamp.)

Importing explicitly also works and is how projects usually spell it: `import Date from "std/date";` declares the same construct as a module binding. The full date surface (getters/setters, formatting, parsing) lives in [Date](/standard-library/08-date).

## `Worker` and `Thread`: ambient names, deep machinery elsewhere

`Worker` (a value binding: `new Worker(...)` resolves) and `Thread` (the worker-thread handle type) are ambient. A worker starts from a module path string or an inline annotated entry arrow:

```ts
const w = new Worker("./worker_echo_impl.cp3");
```

The entry must be annotated (`(thread: Thread<f64, f64>) => { ... }` for inline form), payloads are deep-copied across the boundary, and the checker enforces the whole contract with its own diagnostic family (`CP3905`–`CP3916`: missing annotation, payload not copyable, enclosing-capture refusal, async entry refusal, and more). This page teaches only that the names are import-free; the worker model, message shapes, and termination rules are in [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises) and the concurrency test corpus. Do not start a worker without reading those rules — an unannotated inline entry, a computed (non-literal) path, or a function payload are all refused at check time by design.

## `AbortController` and `AbortSignal` (ambient names)

The cancellation names are ambient too (the same names are importable from `std/network`): `new AbortController()` holding `controller.signal`, `controller.abort(reason?)`, the live `signal.aborted` flag and `signal.reason` text, `signal.throwIfAborted()` as a checkpoint that throws `AbortError`, the one-time `signal.addEventListener("abort", callback)`, and the two signal factories `AbortSignal.timeout(ms)` (a self-aborting deadline whose clock starts at creation) and `AbortSignal.any(signals)` (aborts when any ingredient aborts). This page teaches only that the names are import-free; the cancellation model is taught in [Cancelling work with abort signals](../09-asynchronous-programming/03-patterns/03-cancelling-with-abort-signals.md), with the fetch deep dive in [network errors and timeouts](/standard-library/13-network/01-fetch/05-errors-and-timeouts).

## Type-only standard-library names

For annotation-only use, the `std/*/types` modules (for example `std/url/types`, `std/date/types`) export type names without loading any runtime code: type-only imports exercise no runtime loader and cannot be used as values. Reach for them when a field or parameter kind names a standard type but no constructor is called in that file.

## Recap

- Collections (10), typed arrays (11 constructors + `ArrayBuffer`/`SharedArrayBuffer`/`DataView`), `Date`, `Worker`, and `Thread` are ambient constructor/type names — no import needed, std-module imports still valid where they exist.
- `Record<string, V>` is `Map<string, V>`; `Date` works ambient (`new Date(0)`, `Date.parse`, `fromISOString`) and via `"std/date"`.
- Worker entry shape and payload rules are strictly checked (`CP3905`–`CP3916`) — consult the async chapter before starting a worker.

Back to: [Global builtins index](./index.md) · [Collections](/standard-library/12-collections) · [Typed arrays](/standard-library/16-typed-arrays) · [Console](/standard-library/01-console).
