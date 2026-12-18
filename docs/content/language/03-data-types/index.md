---
title: Data Types
---
## What this chapter covers

A binding can hold many kinds of values, and the compiler records which kind (**type**) each binding may hold — then enforces it on every assignment, argument, and return. This chapter teaches the everyday types and how the compiler works them out: the primitive kinds (`bool`, `undefined`, `null` here; numbers and strings have their own chapters), **type inference** versus written **annotations**, the type names CP3 deliberately rejects, and how to fix the type errors that occur in practice. Type-level spellings for lists, objects, and functions live with their values: [Arrays and Tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples), [Object Shapes and Interfaces](/language/05-values-and-objects/objects/02-object-shapes-and-interfaces), and [Function Types and Type Aliases](/language/09-advanced-types/04-function-types-and-aliases).

## The words in plain language

- A **type** is the kind of a value: the promise about what may sit in a box. `string` means text; `f64` means a floating-point number; `bool` means `true` or `false`.
- **Inference** is the compiler working a type out from the first value, so the kind need not be written explicitly. `let count = 0;` infers `count: i32` (an integer literal starts at `i32` and widens only if the value demands it — see [Numbers](/language/04-numbers)). Inference fills in the note — it never removes it. Once recorded, the type guards every later assignment.
- An **annotation** is the type written explicitly (`let count: f64 = 0;`). Annotations are required exactly where inference has nothing to work from: an absent starting value, an empty list, or a deliberate union.
- Two different "nothing" values exist, on purpose:
  - `undefined` — *no value (yet)*: a `let x;` start, or an omitted optional argument.
  - `null` — an *explicit* nothing: a value deliberately set to "empty" by the program.
  They are not interchangeable: a `f64 | undefined` box refuses `null`, and vice versa. The [undefined and null](/language/03-data-types/02-undefined-and-null) lesson explains when to use each.
- `object` is CP3's spelling for "an untyped value": the box stores whatever the initializer holds, and in return offers *no* named fields. It is covered in [Rejected Type Names](/language/03-data-types/04-rejected-type-names) as the legal replacement for the banned `unknown`/`any` spellings.

## The everyday kinds, at a glance

| Type | Means | Example binding | Taught in |
| --- | --- | --- | --- |
| `i32` (and the other integer/float kinds) | Exact integers and fractions | `const count = 42;` | [Numbers](/language/04-numbers) |
| `string` | Text | `const name: string = "Mira";` | [Strings](/language/05-values-and-objects/strings) |
| `bool` | `true` or `false` | `let ready: bool = false;` | [Booleans](/language/03-data-types/01-booleans) |
| `undefined` | No value yet | `let x: f64 \| undefined = undefined;` | [undefined and null](/language/03-data-types/02-undefined-and-null) |
| `null` | Explicitly empty | `let x: string \| null = null;` | [undefined and null](/language/03-data-types/02-undefined-and-null) |
| `T[]` / `[A, B]` | Lists and fixed-position tuples | `const ids: f64[] = [3, 5];` | [Arrays and Tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples) |
| object shapes / interfaces | Named field checklists | `const u: User = { name: "Asha" };` | [Object Shapes and Interfaces](/language/05-values-and-objects/objects/02-object-shapes-and-interfaces) |
| `object` | Untyped stored value; no fields offered | `let data: object = response;` | [Rejected Type Names](/language/03-data-types/04-rejected-type-names) |

The checker uses these kinds *before* a program runs. `let mode = "safe"; mode = "fast";` is fine (same kind), while the next line, `mode = 3;`, is a compile error — not because `let` is strict about any particular intention, but because the recorded kind is enforced on every assignment.

```ts
import console from "std/console";

const count = 42;
const ratio: f64 = 10 / 4;
const label = "ready";
let ready = true;
let absent: f64 | undefined = undefined;

console.log(`${count} ${ratio} ${label} ${ready} ${absent}`);
```

Expected output:

```text
42 2.5 ready true undefined
```

## The map of this chapter

- [Booleans](/language/03-data-types/01-booleans) — `true`/`false`, the `!` operator, conditions, and CP3's ban on numeric conditions.
- [undefined and null](/language/03-data-types/02-undefined-and-null) — the two nothings, optionality, strict equality, and the `??` fallback operator.
- [Type Inference and Annotations](/language/03-data-types/03-type-inference-and-annotations) — when the compiler fills in the kind, when it must be written, and how integer literals widen.
- [Rejected Type Names: any, void, and unknown](/language/03-data-types/04-rejected-type-names) — the three spellings CP3 rejects on purpose, and what to write instead.
- [Fixing Type Errors](/language/03-data-types/05-fixing-type-errors) — a field guide to the real diagnostic codes (`CP3401`, `CP3411`, `CP3302`, …) and the fix each one is asking for.

Kinds made of other kinds — unions (`A | B`), narrowing, literal types, utility types — live in [Advanced Types](/language/09-advanced-types), where the values for them are also in scope.

## Choosing a type — a working checklist

Before writing an annotation, answer four questions:

1. Can this value be absent? If yes, which nothing — `| undefined`, `| null`, or both?
2. Is this ordinary arithmetic or an exact fixed-width boundary (the [Numbers](/language/04-numbers) chapter)?
3. Is it a plain value, a list, a fixed tuple, a named shape, or a function?
4. Will another part of the program need to *prove* something about it (a guard, a narrowing check)?

## Recap

- A type is an enforced promise about a box's contents; inference writes the promise automatically, annotations write it explicitly — either way it is checked on every use.
- `undefined` (no value yet) and `null` (explicitly empty) are different kinds and never substitute for each other.
- Numbers and strings have their own chapters; unions spell "one of these kinds" and live in Advanced Types.

Next lesson: [Booleans](/language/03-data-types/01-booleans).
