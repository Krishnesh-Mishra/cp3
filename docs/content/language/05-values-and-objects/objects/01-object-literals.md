---
title: Object Literals and Aliasing
---
## What this lesson covers

Two everyday ways of bundling values: the **array** (a numbered row — taught fully in the [Arrays chapter](/language/05-values-and-objects/arrays)) and the **object literal** (a labelled bundle — a value with named fields). This lesson teaches object literals properly, explains the one idea that governs both — **aliasing**, sharing one underlying object through two names — and ends with how to choose the right container for a job.

## The words in plain language

- An **object** is a bundle of named values. Each name is a **property** (also called a **field** when you talk about classes) with its own value: a `user` object might have a `name` property holding `"Asha"` and an `active` property holding `true`.
- An **object literal** is an object written out on the spot, in braces: `{ name: "Asha", active: true }`. "Literal" means "written literally, here".
- A **shape** is the list of property names and their kinds that an object is expected to have. An **interface** is a named shape you can reuse (full treatment in [Classes and interfaces](/language/05-values-and-objects/objects)).
- A **reference** is a handle pointing at an object. Copying a reference copies the handle, not the object.

## Object literals, and checking them against a shape

Property values are inferred from their initialisers — `"Asha"` makes `name` a `string`, `true` makes `active` a `bool`. You can also pin a shape with an interface annotation, and the compiler then checks the literal against it: missing properties and wrong kinds are compile errors, and a fresh literal with *extra* properties is flagged too, which catches typos early.

```ts
import console from "std/console";

interface User {
  name: string;
  active: bool;
}

const user: User = { name: "Asha", active: true };
console.log(user.name); // Asha
console.log(`${user.active}`); // true
user.name = "Asha R.";
console.log(user.name); // Asha R.
```

Writing a property that the shape does not declare, or omitting one it requires, fails at compile time — the braces are checked, not just trusted:

```ts
interface User {
  name: string;
  active: bool;
}

// const bad: User = { name: "Bo" };              // missing "active" — compile error
// const extra: User = { name: "Bo", active: true, age: 9 };  // excess "age" — compile error
```

### Open shapes: index signatures

Sometimes the property names are not known ahead of time. An **index signature** — `[name: string]: f64` — says "any string-named property holds a number":

```ts
interface ScoreTable {
  [name: string]: f64;
}

const table: ScoreTable = { ada: 9, bo: 4 };
console.log(`${table["ada"]}`); // 9
```

With an index signature, extra properties are accepted (everything must still be a `f64`). If the key set matters at run time — you need to iterate keys, check presence, delete entries — use a `Map` instead (see [Choosing a Container](/language/05-values-and-objects/arrays)). Index signatures are for *shapes*; `Map` is for *dynamic collections*. CP3 does not offer index signatures on arbitrary classes.

## Building a new object from an old one: spread

**Spread** — writing `...base` inside a new literal — copies `base`'s properties into the new object, in order. A property written *after* the spread overrides the copied one. The result is a brand-new object; `base` is untouched. But it is a **shallow** copy: nested objects inside are shared, not cloned.

```ts
import console from "std/console";

const base = { x: 1, y: 2 };
const extended = { ...base, y: 3 };
console.log(`${extended.x} ${extended.y}`); // 1 3
console.log(`${base.y}`); // 2 — base unchanged
```

When the spread source has a statically known closed shape, its fields join the new object's shape — that is why `extended.y` type-checks. An open or computed source keeps the result's shape open rather than inventing fields.

## The governing idea: aliasing

Here is the single most important behaviour of arrays and objects, stated once and for all:

> **Assigning an array or object copies the *handle*, not the contents. Two names can steer the same underlying object, and a change made through one name is visible through the other.**

```ts
import console from "std/console";

const original = { count: 1 };
const alias = original; // same object, second name
alias.count = 2;
console.log(`${original.count}`); // 2 — the change is visible here too
```

`const` does not change this. `const` only forbids *rebinding the name* to a different object; the object's insides stay editable through any alias. That is why `original.push(...)` on `const original = [...]` is legal (see [Adding and Removing Array Elements](/language/05-values-and-objects/arrays/03-adding-and-removing-array-elements)).

When you genuinely want a separate container:

- Arrays: `slice()` or `Array.from(arr)` — a new row with the same values (still shallow: inner objects are shared).
- Objects: spread into a fresh literal, `{ ...obj }`.
- `Object.assign(target, source)` is the mutating cousin: it copies properties *into* `target` and returns `target`. With a fresh literal target it merges sources in order (later sources win); with an existing variable it edits that object in place. The full `Object.*` surface lives in [Global builtins](/language/15-global-built-ins).

## Array type spellings, and choosing a container

Array annotations (`f64[]`, `Array<T>`, `readonly f64[]`, tuple types) are taught with array types in [Arrays and Tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples) — including the precise meaning of `readonly` there: an accepted read-intent marker the checker drops, **not** a freeze (writes through a `readonly`-typed binding are not rejected; `const` protects the name, and `as const` protects a literal's direct fields — see [Mutability and Immutability](/language/02-variables-and-constants/04-mutability-and-immutability)). Reading `scores[0]` is fully checked (see [Creating and Indexing Arrays](/language/05-values-and-objects/arrays/02-creating-and-indexing-arrays) for the out-of-range rules — a catchable Error, not `undefined`).

## Choosing a container

| Your data is… | Use | Why |
| --- | --- | --- |
| An ordered row you index by position | `T[]` | Position access, `length`, the whole [Arrays chapter](/language/05-values-and-objects/arrays) |
| Key → value pairs with run-time keys | `Map<K, V>` | Lookup, insertion-order iteration, presence checks |
| A set of distinct values | `Set<T>` | Membership tests without duplicates |
| Fixed-width numbers / binary layouts | typed arrays | Exact element widths and conversions ([Native types](/language/04-numbers/)) |
| Raw bytes and encoding conversion | `Buffer` | Byte strings, transcoding ([Native types](/language/04-numbers/)) |

These are deliberately different families with different bounds and mutation behaviour. Choosing by the *shape of the question* ("where is it?" → array; "what goes with this key?" → Map; "have I seen it?" → Set) avoids most container bugs.

The `Map` and `Set` rows are standard-library types, not language built-ins: import them from `std/collections` (for example, `import { Map } from "std/collections";`) — see the [Collections chapter](/standard-library/12-collections).

## Recap

1. An object literal bundles named properties; an interface annotation checks the bundle's shape at compile time, including missing/excess properties on fresh literals.
2. Index signatures describe open shapes; run-time key sets belong to `Map`.
3. Spread builds a new object shallowly: later properties win, nested objects stay shared.
4. Aliasing: names copy handles, not contents. `const` protects the name, not the insides. Copy deliberately with spread/`slice`/`Array.from` when you need independence.

Next lesson: [Classes and interfaces](/language/05-values-and-objects/objects) — objects with behaviour attached, and the contracts they can promise to satisfy.
