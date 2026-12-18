---
title: Mutability and Immutability
---
## What this lesson covers

The most misunderstood sentence in this course is "`const` means the value cannot change". It does not. This lesson separates the two questions that are often merged into one — *may this name be moved to a different value?* and *may the thing the name points at be changed?* — and answers each precisely.

## The words in plain language

- **Reassigning a binding** moves the label: `name = other;`. `const` forbids exactly this, in every disguise (`=`, `+=`, `++`, through a closure).
- **Mutating a value** changes the contents behind a label: pushing onto a list, assigning a field, calling a method that updates shared state. `const` does not, by itself, forbid this.
- An **alias** is a second name pointing at the same contents. Mutating through one alias is visible through the other — they share the thing behind the labels.
- **`let` versus `const`** controls only the first question (may the label move?). The *kind* of the value and the rules of its operations control the second.

In other words: `const` glues the label to the box. It does not lock the box.

## The core pattern, combined

```ts
import console from "std/console";

const readings: f64[] = [10, 20];
readings.push(30);
readings[0] = 11;

const config = { retries: 2 };
config.retries = 3;

console.log(`${readings.length} ${readings[0]} ${config.retries}`);
```

Expected output:

```text
3 11 3
```

- `readings.push(30)` and `readings[0] = 11` *mutate* the list. The label `readings` never moved, so `const` is satisfied.
- `config.retries = 3` mutates a field of the object behind the label. Again, no label moved.
- What `const` *does* forbid, on the very next line, is moving the labels: `readings = [30, 40];` or `config = { retries: 4 };`. Those are compile errors (`CP3408`).

## Three assignments, three different rules

| Operation | What changes | Controlled by |
| --- | --- | --- |
| `name = other;` | Which value the label points at | `const` (forbidden) vs `let`/`var` (allowed) |
| `record.count = 4;` | A field of the pointed-at object | The field's declared kind, access rules, and any readonly-like marking |
| `items[index] = value;` | An element of the pointed-at list | The element kind and index rules |

The middle row hides a subtlety: whether a *particular field* may be written depends on more than the binding. A field declared `readonly` on a class cannot be assigned outside its class rules; an `as const` object's fields reject writes entirely (`CP3625`); an interface field is writable when the binding and shape permit. `const` alone answers none of those questions — it answers only the first row.

## Aliases: two labels, one contents

```ts
import console from "std/console";

const a = [1, 2];
const b = a;
b.push(3);

console.log(`${a.length} ${b.length}`);
```

Expected output:

```text
3 3
```

`b = a` copies the *label reference*, not the contents: both names point at the same list, so pushing through `b` grows the list seen through `a`. This sharing is why list and object parameters behave the same way — a function receiving a list can mutate the caller's list through it (unless the parameter kind is `readonly f64[]`, which signals read intent; see [Arrays and tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples) for what that marker does and does not enforce today). Primitive values (`f64`, `string`, `bool`) do not share this way: `let x = 5; let y = x; y = 6;` leaves `x` at `5`, because numbers are copied by value. The test suite pins both behaviours (`array_share_ref`, `prim_number_copy`).

## Captures keep the same rule

A closure (a function that remembers surrounding names — taught in [Functions](/language/08-functions-and-closures/05-closures)) obeys the identical split:

- Capturing a `const` name never unlocks reassignment through the closure.
- Capturing a `let` name lets the closure update it, and the update is visible outside:

```ts
import console from "std/console";

let total = 0;
const add = (value: f64): undefined => {
  total = total + value;
};
add(5);

console.log(`${total}`);
```

Expected output:

```text
5
```

Give mutable shared state a clear owner like this. Capturing does **not** make the state thread-safe: the [Async and concurrency](/internal-engineering/06-optimization-inventory/02-async-and-promises) pages explain what sharing across event-loop turns and worker threads does and does not guarantee. `const` on a name pointing at mutable contents establishes no synchronization at all.

## Choosing the declaration, honestly

| Need | Declaration |
| --- | --- |
| Name set once, never replaced | `const` (the default recommendation) |
| Name replaced during the run | `let` |
| Contents change, label does not | Usually `const` — mutation is a contents question |
| Value may start absent, arrive later | `let` with an explicit union kind (`T \| undefined`) |

Prefer the narrowest label rule that matches the code. It tells the checker — and every reader — which operations are intended.

## Freeze marks and typed arrays

- **`Object.freeze` and friends** mark values in a small registry: freeze *queries* (`isFrozen`) work through variables and on nested values, but *write* enforcement (the `Object.assign` throw) only follows the directly-visible form, and freeze is never deep — nested values stay unfrozen. The exact surface is taught in [Global builtins](/language/05-values-and-objects/objects/09-the-object-builtin). Do not build a safety argument on it.
- **Typed arrays** apply their slot conversion rules and support integer index types; do not transfer ordinary-array assumptions to them — see [Typed arrays](/standard-library/16-typed-arrays).

## Common misconceptions, retired

- *"`const` means immutable object."* It means the binding cannot be reassigned. Contents follow their own rules.
- *"`let` makes a value dynamically typed."* The kind is still enforced on every assignment.
- *"`const` array cannot change."* `push`, index assignment, and friends mutate contents happily.
- *"Immutability implies thread safety."* It implies neither ownership nor synchronization.

## Recap

- Two separate questions: may the label move (`const`/`let`), and may the contents change (kind and operation rules).
- Aliases share contents for lists/objects; primitives copy by value.
- Closures obey the same split; captured `let` is shared state with one obvious owner.

Next lesson: [Scope and initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization) — where names can be seen, and when they receive their first value.
