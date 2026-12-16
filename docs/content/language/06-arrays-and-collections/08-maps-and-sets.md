---
title: Maps and Sets
---
## What this lesson covers

Two collection types for questions arrays answer badly: **`Map<K, V>`** — look a value up by a key ("what goes with this name?") — and **`Set<T>`** — remember which things you have seen, each at most once ("have I seen this before?"). Both are **ambient**: usable with `new` and as annotation spellings with no import, and the same names are also importable from `"std/collections"`. The full member lists for every collection type live in the standard library's [Collections chapter](/standard-library/12-collections); this page teaches the language-level rules: construction, type arguments, key rules, and walking the entries.

## The words in plain language

- A **key** is a label you look up by; a **value** is what lives under that label. A `Map` stores key–value pairs, one value per key.
- An **element** is one stored thing with no label. A `Set` stores elements, each at most once.
- **Type arguments** are the kinds you write between angle brackets at construction — `new Map<string, f64>()` says "string keys, number values". They are **required**: `new Map()` with no type arguments is a compile error (`CP3401`).
- **`size`** is a property, not a method: `map.size` counts entries, with no parentheses. Its type is `usize`.
- **Insertion order** is the order entries were first put in. Replacing the value under an existing key keeps its original position; deleting a key and adding it again sends it to the end.

## Creating maps and sets

```ts
import console from "std/console";

const map = new Map<string, f64>();
map.set("a", 1);
map.set("b", 2);
const set = new Set<string>(["x", "y"]);

console.log(`${map.get("a")} ${set.size}`);
console.log(`${map.get("missing")}`);
console.log(`${map.has("b")} ${set.has("x")}`);
```

Expected output:

```text
1 2
undefined
true true
```

- `new Map<string, f64>()` creates an empty map with string keys and `f64` values. The type arguments are part of the construction — without them the checker cannot proceed.
- `set.add(...)` puts an element in a `Set`; adding a value that is already there changes nothing, because a set holds each value at most once.
- `get` on a missing key returns `undefined` — always (`Map.get` returns the value kind *or* `undefined`). Use `has` when "absent" must be told apart from a stored `undefined`-shaped value, and to test membership before reading.
- A collection can be a class field with a declared type, and its `entries()` pairs (`[K, V]`) are storable, iterable, and spreadable:

```ts
import console from "std/console";

class Holder {
  items: Map<string, f64> = new Map<string, f64>();
}
const h = new Holder();
for (const [k, v] of h.items.entries()) {
  console.log(`${k}=${v}`);
}
```

## Constructing from existing data

Both constructors accept starting data: `new Map<K, V>(entries)` takes `[key, value]` pairs, and `new Set<T>(array)` takes an array of elements (duplicates in the array collapse to one). The static `Map.groupBy(list, keyFn)` groups a list by a callback's key into a `Map` — the `Object.groupBy` builtin covers the string-key case with the same result shape (see [The Object Built-in](/language/11-objects-and-custom-types/09-the-object-builtin)).

The wildcard spelling **`Record<string, V>` is exactly `Map<string, V>`** — the same kind, canonicalized everywhere. Write whichever reads better; they are interchangeable in annotations.

## Key rules

- A `Map` key must be a **primitive** kind (number kinds, `string`, `bool`, `null`/`undefined` unions of those): a class instance used as a key is a compile error (`CP3401`).
- In a `Set`, class instances are allowed and compare by **identity**: two distinct objects with equal fields are two different elements.
- `keys()`, `values()`, and `entries()` return **plain arrays** — `entries()` gives `[K, V][]` tuples. Spread works too: `[...map]` and `[...set]` produce arrays of pairs and elements.

## Walking a map or set

You cannot loop `for...of` directly over a `Map` or `Set` — the checker refuses it, because the iteration sources are arrays. Loop over the arrays the collection hands you instead:

```ts
import console from "std/console";

const counts = new Map<string, f64>();
counts.set("apples", 3);
counts.set("pears", 5);

for (const [name, count] of counts.entries()) {
  console.log(`${name}=${count}`);
}
for (const key in counts) {
  console.log(key);
}
```

Expected output:

```text
apples=3
pears=5
apples
pears
```

- `for...of` over `entries()` visits `[key, value]` pairs in insertion order; destructuring the pair in the loop header (`const [name, count]`) is the everyday shape.
- `for...in` over a `Map` visits its keys in insertion order (over a `Set` it visits indexes). Plain objects are **not** a `for...in` source — when the keys are data, use a `Map` (see [The for...in Loop](/language/09-loops/04-the-for-in-loop)).

## Ambient or imported — both spellings work

```ts
import { Map, Set } from "std/collections";
```

`Map` and `Set` are ambient names the language declares itself, in value and annotation position alike: `new Map<string, f64>()` and `let m: Map<string, f64>` need no import. Importing the same names from `"std/collections"` is equally valid and behaves identically — source compatibility in both directions (the import declares a user binding, which then shadows the ambient one). Aliased imports (`Map as M`) also lower correctly for these names.

## Choosing between array, object, Map, and Set

| Your data is… | Use | Why |
| --- | --- | --- |
| An ordered row you index by position | `T[]` | Position access, `length`, the array lessons in this chapter |
| Fixed named fields, known in your code | an object literal / interface shape | Field names are part of the type; the compiler checks them |
| Key → value pairs with run-time keys | `Map<K, V>` | Lookup by data-shaped keys, presence checks, insertion-order walking |
| A set of distinct values | `Set<T>` | Membership tests without duplicates |

## Recap

- `Map<K, V>` looks values up by primitive keys; `Set<T>` remembers distinct elements. Both are ambient and also importable from `"std/collections"`.
- Type arguments at construction are required (`new Map()` alone is `CP3401`); `size` is a `usize` property.
- `get` answers `undefined` for a missing key — test with `has`.
- Walk maps and sets through the plain arrays from `keys()`/`values()`/`entries()`, through spread, or with `for...in`; a direct `for...of` over the collection itself is refused.
- Member lists for Map, Set, and the other eight collection types live in the standard library's [Collections chapter](/standard-library/12-collections).
