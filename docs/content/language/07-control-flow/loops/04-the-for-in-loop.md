---
title: The for...in Loop
---
## What this lesson covers

`for...in` visits the **keys** of a collection rather than its values: indexes for an array, keys for a `Map`. It is the appropriate loop when the *positions* are required. One hard boundary: plain objects and class instances are **rejected** (`CP3805`) — this lesson explains why, and what to use instead.

## The words in plain language

- A **key** is the label that identifies an entry: the index `0, 1, 2…` of an array box, or the lookup key (`"b"`) of a `Map` entry.
- To **enumerate** is to list keys one by one. `for...in` is the enumerating loop.
- The loop variable receives the key in its native kind: a `f64` for arrays and Sets (their positions), the key type `K` for a `Map<K, V>`.

## What each collection yields

| Source | Loop variable receives | Order |
| --- | --- | --- |
| `T[]` array | each index, as a `f64` (`0, 1, 2, …`) | ascending |
| `Map<K, V>` | each key, as a `K` | insertion order |
| `Set<T>` | each insertion index, as a `f64` | ascending |

```ts
import console from "std/console";

const a = [10, 20, 30];
for (const index in a) {
  console.log(index); // 0, 1, 2 — each is a f64, not text
}
```

```ts
import console from "std/console";
import { Map } from "std/collections";

const m = new Map<string, f64>();
m.set("b", 2);
m.set("a", 1);
for (const k in m) {
  console.log(k); // b, then a — insertion order, not sorted
}
```

## The rejected case: plain objects and classes (`CP3805`)

```ts
// const user = { name: "Ada" };
// for (const k in user) { … }  // compile error CP3805
```

CP3 rejects `for...in` over a plain object or class instance because such a value's key set is **known at compile time** from its shape: enumerating it at run time would only re-list names the compiler already knows — and in JavaScript that pattern is a notorious source of bugs (inherited keys, ordering surprises). CP3's answer: access fields **by name** when the shape is fixed, and use a `Map<K, V>` when the keys genuinely are dynamic data. The same rejection applies to class instances.

## One combined example

```ts
import console from "std/console";
import { Map } from "std/collections";

const scores = [7, 9, 8];
for (const [i, value] of scores.entries()) {
  console.log(`${i}:${value}`); // 0:7  1:9  2:8 — index + value together
}
const tags = new Map<string, bool>();
tags.set("new", true);
tags.set("sale", false);
for (const tag of tags.keys()) {
  console.log(tag); // new, sale — the for...of-friendly spelling
}
```

## `for...in` vs `for...of`: choosing

| You need… | Loop |
| --- | --- |
| Every value of an array/string | `for...of` |
| Array indexes (values via `arr[i]`) | counted `for`, or `for...in` |
| Map keys | `for...in` over the Map, or `for...of` over `map.keys()` |
| Fields of a fixed-shape object | direct access by name — never `for...in` (`CP3805`) |

## Common pitfalls

1. **Using `for...in` on a plain object** → `CP3805`. Fixed shapes are accessed by name; dynamic keys belong in a `Map`.
2. **Indexing with the `for...in` variable** — over an array that variable is an `f64`, and array indexes must be integer kinds: `scores[i]` with it is a compile error (`CP3411`). Use `entries()` (which hands you an integer-kind index) or convert explicitly when you need index + value together.
3. **Expecting sorted Map keys** — enumeration is insertion order. Sort `[...map.keys()]` yourself if you need alphabetical.

## How it works underneath

`for...in` walks the collection's *run-time key set*: the array's live index range, the Map's insertion-ordered key list. Because the key set is a run-time fact, the loop reads the collection fresh — entries added during the walk follow the collection's own insertion rules, so prefer collecting first and mutating after when that matters.

## Recap

- `for...in` yields indexes (`f64`) for arrays/Sets and keys (`K`) for Maps, in insertion order for Maps.
- Plain objects and class instances are rejected with `CP3805` — by-name access for fixed shapes, `Map` for dynamic keys.

Next lesson: [Break, Continue, and Labels](/language/07-control-flow/loops/05-break-continue-and-labels) — leaving loops early, skipping passes, and aiming at outer loops.
