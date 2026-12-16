---
title: Copying Values with structuredClone
---
## What this lesson covers

The deep-copy global **`structuredClone(value)`**: what it copies, why a plain assignment or a shallow copy is not the same thing, and when a deep copy is the right tool. No import is needed.

## The words in plain language

- An **alias** is a second name pointing at the same contents. Mutating through one alias is visible through the other.
- A **shallow copy** builds a new outer value but copies the fields or elements as they are, so values nested inside are still shared.
- A **deep copy** builds new storage at every level, so changing the copy cannot reach back into the original.
- **`structuredClone(value)`** takes exactly one supported value and returns a deep copy at the same kind: `structuredClone(value): <same type>`. The supported shapes are primitives, text, lists, records, and class instances built from those.

## Aliasing refresher: two names, one object

Assignment copies the label, not the contents. Changing the object through either name changes what both names see. This is taught in full in [Mutability and immutability](/language/02-variables-and-constants/04-mutability-and-immutability); the short version is:

```ts
import console from "std/console";

const a = { count: 1 };
const b = a;
b.count = 2;
console.log(`${a.count} ${b.count}`);
```

Expected output: `2 2`

- `b = a` does not copy the object; `a` and `b` now name the same contents.
- `b.count = 2` mutates the one shared object, so `a.count` also reads `2`.
- Primitives behave differently: numbers, text, and booleans are copied by value, so no aliasing surprise arises there. The sharing above is a list-and-record (and class instance) phenomenon.

## A deep copy: `structuredClone`

`structuredClone` deep-copies the value and returns it at the argument's kind, in fresh storage that later mutation cannot reach back through:

```ts
import console from "std/console";

const original = { name: "Ada", scores: [10, 20] };
const copy = structuredClone(original);
copy.scores.push(30);
copy.name = "Bo";
console.log(`${original.name} ${original.scores.length} ${copy.name} ${copy.scores.length}`);
```

Expected output: `Ada 2 Bo 3`

- `structuredClone(original)` returns a new value of the same kind: a record with a `name` field and a `scores` list, built in new storage.
- `copy.scores.push(30)` grows only the copy's list, and `copy.name = "Bo"` changes only the copy's field.
- The original is untouched: `original.name` is still `"Ada"` and `original.scores` still has length `2`, even though the mutation reached into a *nested* list. That reach into nested values is what makes the copy deep rather than shallow.
- The copy keeps the original's type, so field access on `copy` is checked exactly as field access on `original` is. The same applies to class instances built from the supported shapes: the clone is an instance of the same class, with its own fields.

## Contrast: shallow copies share nested values

Spread copies the known fields of an object into a new object -- `{ ...base, y: 3 }` copies the fields of `base` and adds or overrides `y` -- but it is a shallow copy: objects nested inside are still shared, not cloned. `Object.assign(target, ...sources)` is a field copy of the same kind: it copies fields from every source into the target and returns the target (a fresh literal target gains a merged shape; a reused binding target keeps its declared shape). Neither reaches into nested values:

```ts
import console from "std/console";

const base = { name: "Ada", settings: { retries: 2 } };
const shallow = { ...base };
shallow.settings.retries = 5;
console.log(`${base.settings.retries} ${shallow.settings.retries}`);
```

Expected output: `5 5`

- `{ ...base }` builds a new outer record, so the two outer records are different values.
- But `settings` is a nested record, and the shallow copy carries the same nested contents behind it -- an alias, exactly as in the refresher above.
- So `shallow.settings.retries = 5` is visible through `base` too: both read `5`. Only `structuredClone` would have given the copy its own nested `settings`.

## When to clone, and the limits

Reach for `structuredClone` when the copy is meant to live its own life:

- You need a working copy you will mutate -- including nested lists and records -- while the original must stay as it was.
- You need a snapshot of a value before later changes, so the snapshot keeps the earlier contents at every level.
- You are about to hand a value to code that mutates nested contents, and the caller's original must not change through it.

The limits are the supported shapes, stated plainly:

- Pass exactly one supported value: numbers, text, lists, records, class instances built from those, and structures built from them. Values outside the supported shapes are outside the taught surface -- do not build on them.
- The result has the same kind as the argument, in brand-new storage; it is a copy, never the original itself and never an alias of any part of it.
- Cloning is a value operation, not a safety lock: the clone is an ordinary mutable value of the same kind, and the aliasing rules apply to it just as they do to any other value.

## Recap

- Assignment aliases: two names, one contents, so a change through one name shows through the other.
- Spread and `Object.assign` copy fields shallowly; nested lists and records are still shared, so nested mutation reaches the original.
- `structuredClone(value)` returns a deep copy at the same kind in fresh storage -- primitives, text, lists, records, class instances built from them, and structures built from them -- so mutating the clone, nested values included, never touches the original.
- Clone when a copy must diverge from the original at every level, or when a snapshot must keep earlier contents.

Next lesson: [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers).
