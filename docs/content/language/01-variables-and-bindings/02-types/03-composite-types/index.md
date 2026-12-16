---
title: Describing lists and objects as types
---
## What this lesson covers

A list, a bundle of named fields, and even a function each need a kind. This chapter teaches how to *spell and check* those kinds. Honestly framed: these are the spellings and checks for kinds you will use as actual values in the later Lists, text, objects and classes chapter -- everything here is taught in full, but operations on those values live there.

## The words in plain language

- An **array type** `T[]` means "a list whose every element is a `T`", such as `f64[]`. `Array<T>` spells the same kind.
- A **tuple type** `[A, B]` means a fixed-length row whose each position has its own kind.
- A **shape** is a checklist of fields and their kinds; an **interface** is that checklist given a reusable name.
- A **function type** such as `(n: f64) => f64` describes a callable by its parameter and result kinds.
- A **type alias** (`type Num = f64;`) is a nickname for a kind, and a **literal type** (`"a" | "b"`) names specific values as the whole kind.

```ts
import console from "std/console";

interface UserSummary {
  id: f64;
  name: string;
}

const ids: f64[] = [3, 5, 8];
const point: [f64, f64] = [12, 8];
const user: UserSummary = { id: 7, name: "Ada" };

console.log(`${ids.length} ${point[0]} ${user.name}`);
```

Expected output:

```text
3 12 Ada
```

## The map of this chapter

- [Arrays and tuples as types](./01-arrays-and-tuples.md) -- list kinds (`f64[]`, `Array<string>`) and fixed-position kinds (`[f64, string]`), as types.
- [Object shapes and interfaces](./02-object-shapes-and-interfaces.md) -- named record shapes, required and optional (`?`) fields, and extra-field rules.
- [Function types and aliases](./03-function-types-and-aliases.md) -- describing a function as a kind, and giving any kind a reusable nickname with `type`.
- [Literal types and enums](./04-literal-types-and-enums.md) -- kinds made of specific values (`"a" | "b"`), `as const`, and enum names used as types.

## Recap

- Spell the kind here; use the values later in [Lists, text, objects and classes](../../../04-values-and-objects/index.md).
- Arrays have one element kind; tuples have a kind per position; shapes check field by field.
- Aliases and literal unions name reusable or closed sets of possibilities.

Next lesson: [Arrays and tuples as types](./01-arrays-and-tuples.md).
