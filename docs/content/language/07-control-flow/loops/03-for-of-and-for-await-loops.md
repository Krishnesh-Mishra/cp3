---
title: for...of and for await Loops
---
## What this lesson covers

`for...of` visits **every item** of a collection, one at a time, without counting: *for each value in the row, do this*. It is the default loop for collections. `for await` is its async sibling for rows of promises. This lesson also states plainly what `for...of` does **not** accept in CP3 — because that boundary surprises everyone coming from JavaScript.

## The words in plain language

- To **iterate** is to visit items one by one. **Iteration** is one visit.
- An **iterable** is a value whose items can be visited in order. In CP3, the supported iterables for `for...of` are exactly: **arrays** (`T[]`, item by item) and **strings** (character by character, whole code points).
- A **promise** is a placeholder for a value that will arrive later (the async chapter covers promises in depth).

## Visiting an array

```ts
import console from "std/console";

const scores = [8, 10, 9];
let total = 0;
for (const score of scores) {
  total = total + score;
}
console.log(`${total}`); // 27
```

The loop variable takes each element's type automatically, and — unlike the counted loop — there is no index to keep in bounds. When you *do* need positions, `for...of` over `entries()` pairs them for you (see [Slicing, Copying, and Joining Arrays](/language/05-values-and-objects/arrays/07-slicing-copying-and-joining-arrays)).

## Visiting a string: whole characters

String `for...of` visits complete **code points** (whole characters) in order — an emoji arrives as one item, not four bytes:

```ts
import console from "std/console";

let out = "";
for (const ch of "A😀B") {
  out = out + ch + ".";
}
console.log(out); // A.😀.B.
```

This is the safe way to walk text (contrast with byte indexing — see [String Length and Indexing](/language/05-values-and-objects/strings/02-string-length-and-indexing)).

## What `for...of` rejects — read this before debugging

A `Map`, a `Set`, a typed array, or a custom class used directly in `for...of` is a **compile-time type error** in CP3. There is no general iterator protocol to fall back on. The supported workarounds:

- Collections offer `values()`/`keys()`/`entries()` which return plain arrays — iterate those.
- Or spread the collection into an array first: `for (const pair of [...map])`, then iterate the array.

```ts
import console from "std/console";
import { Map } from "std/collections";

const m = new Map<string, f64>();
m.set("b", 2);
m.set("a", 1);

// Direct:  for (const k of m) { … }          // compile error — Map is not a for...of source
for (const k of m.keys()) {
  console.log(k); // b, then a — insertion order
}
for (const pair of [...m]) {
  console.log(`${pair[0]}=${pair[1]}`); // b=2, then a=1
}
```

For the key-walking form that *does* accept collections directly, see the next lesson: [`for...in`](/language/07-control-flow/loops/04-the-for-in-loop).

## `for await`: visiting a row of promises

Prefixing the loop with `await` changes what the loop variable holds: each element is *awaited* (resolved) before the body sees it. A promise of a number yields a number; anything else is yielded as itself. This is **not** an async-iterator protocol — it is ordinary `for...of` with an await on each item. It is legal only inside an `async` function or at the top level.

```ts
import console from "std/console";

async function showLines(): Promise<undefined> {
  const lines: Promise<string>[] = [Promise.resolve("first"), Promise.resolve("second")];
  for await (const line of lines) {
    console.log(line); // first, then second — promises already resolved
  }
}
```

(`Promise.resolve` is part of the global builtins — see [Global builtins](/language/15-global-built-ins). Async functions and `await` in full live in the functions/async chapters.)

## One combined example

```ts
import console from "std/console";

const words = ["ash", "maple", "oak"];
for (const w of words) {
  console.log(`${w}:${w.length}`); // ash:3 maple:5 oak:3
}
let letters = 0;
for (const ch of "héllo") {
  letters = letters + 1; // five characters visited (é counts once)
}
console.log(`${letters}`); // 5
```

## Common pitfalls

1. **`for...of` over a `Map`/`Set`/typed array/class** → compile error. Use `values()`/`keys()` arrays or spread into an array.
2. **Expecting bytes from string iteration** — you get whole code points. For raw bytes, index the string (see the strings chapter).
3. **Reassigning the loop variable** (`for (const x of …) { x = … }`) — the binding is per-item; declare with `let` only if you truly reassign within the body, and remember it does not write back into the collection.
4. **Mutating the array during iteration** — the walk is over the array value as bound when the loop starts, and CP3 does not guarantee that pushes during the walk are visited (no test pins mutating the source array mid-walk). Prefer building a new array with `map`/`filter` when the shape is changing.

## How it works underneath

- At compile time the loop is bound to the array's (or string's) element/code-point type; a narrowed binding iterates at its narrowed type, so `for (const x of narrowed) { x.length }` type-checks after a guard.
- Array iteration reads the current contents each step (no snapshot). String iteration decodes code points on the fly from the stored UTF-8 bytes.
- `for await` emits the same walk with an `await` applied to each fetched element.

## Recap

- `for...of` supports arrays (items) and strings (code points) — nothing else.
- Collections: iterate `values()`/`keys()`/`entries()` arrays, or spread first.
- `for await` (async contexts only) hands you each element already resolved; it is not an async-iterator protocol.

Next lesson: [The for...in Loop](/language/07-control-flow/loops/04-the-for-in-loop) — visiting keys and indexes instead of values.
