---
title: "Types and inference"
---
## What this lesson covers

Creating a labelled box (a **binding**) and moving its value are covered in the preceding lessons. This chapter answers the next question: *what kinds of values may a box hold, and how does the compiler stop the wrong kind from being placed in it?* That kind is its **type**.

The chapter covers the following:

1. Name the everyday value kinds: `number`, `string`, `boolean`, `undefined`, and `null`.
2. Read a **union** type (`number | undefined`) and use the guards that make unions safe to use (**narrowing**).
3. Describe lists, tuples, object shapes, and function shapes *as types* — operations on those values are covered in later chapters; this chapter covers spelling and checking the kinds.
4. Fix the type errors that occur in practice, using the compiler's own diagnostic codes.

## The words in plain language

- A **type** is the kind of a value: the promise about what may sit in a box. `string` means text; `number` means a floating-point number; `boolean` means `true` or `false`.
- **Inference** is the compiler working a type out from the first value, so the kind need not be written explicitly. `let count = 0;` infers `count: number`. Inference fills in the note — it never removes it. Once recorded, the type guards every later assignment.
- An **annotation** is the type written explicitly (`let count: number = 0;`). Annotations are required exactly where inference has nothing to work from: an absent starting value, an empty list, or a deliberate union.
- A **union** (`A | B`) means "one of these kinds". `number | undefined` means "a number, or nothing yet". The vertical bar is pronounced "or".
- Two different "nothing" values exist, on purpose:
  - `undefined` — *no value (yet)*: a `let x;` start, or an omitted optional argument.
  - `null` — an *explicit* nothing: a value deliberately set to "empty" by the program.
  They are not interchangeable: a `number | undefined` box refuses `null`, and vice versa. The [undefined and null lesson](./01-primitive-types/04-undefined-and-null.md) explains when to use each.
- `object` is CP3's spelling for "an untyped value": the box stores whatever the initializer holds, and in return offers *no* named fields. It is covered in the [retired type names lesson](./04-retired-type-names.md) as the legal replacement for the banned `unknown`/`any` spellings.

## The everyday kinds, at a glance

| Type | Means | Example binding |
| --- | --- | --- |
| `number` | A 64-bit floating-point value (fractions included) | `let price: number = 12.5;` |
| `string` | Text | `const name: string = "Mira";` |
| `boolean` | `true` or `false` | `let ready: boolean = false;` |
| `undefined` | No value yet | `let x: number \| undefined = undefined;` |
| `null` | Explicitly empty | `let x: string \| null = null;` |
| `object` | Untyped stored value; no fields offered | `let data: object = response;` |

The checker uses these kinds *before* a program runs. `let mode = "safe"; mode = "fast";` is fine (same kind), while the next line, `mode = 3;`, is a compile error — not because `let` is strict about any particular intention, but because the recorded kind is enforced on every assignment.

## The map of this chapter

### The primitive kinds (one lesson each)

- [`number`](./01-primitive-types/01-number.md) — the everyday numeric kind: fractions, division, literal spellings (`0x`, `0b`, `_` separators), and the exact-integer boundary every programmer must respect.
- [`string`](./01-primitive-types/02-string.md) — text as a *kind*: literals, template literals, and the one encoding fact (UTF-8) that differs from JavaScript behaviour. String *operations* live in the values chapter.
- [`boolean`](./01-primitive-types/03-boolean.md) — `true`/`false`, conditions, and CP3's ban on numeric conditions.
- [`undefined` and `null`](./01-primitive-types/04-undefined-and-null.md) — the two nothings, optionality, and the `??` fallback operator.

### Inference and unions

- [Inference and annotation](./02-inference-and-unions/01-inference-and-annotation.md) — when the compiler fills in the note, when it must be written, and how the rule changes in a `"native"` package.
- [Nullable and union types](./02-inference-and-unions/02-nullable-and-union-types.md) — spelling "or" types, optional parameters, optional chaining (`?.`), and the nullish fallback (`??`).
- [Type narrowing](./02-inference-and-unions/03-type-narrowing.md) — how a proven check ("it is not `undefined` here") permits a union value to be used safely on the next line.

### Composite kinds (spellings and checks)

- [Arrays and tuples](./03-composite-types/01-arrays-and-tuples.md) — list kinds (`number[]`) and fixed-position kinds (`[number, string]`), as *types*. Operations are in the values chapter.
- [Object shapes and interfaces](./03-composite-types/02-object-shapes-and-interfaces.md) — named record shapes, required and optional fields, extra-field rules, and index signatures.
- [Function types and aliases](./03-composite-types/03-function-types-and-aliases.md) — describing a function as a kind, and giving any kind a reusable nickname with `type`.
- [Literal types and enums](./03-composite-types/04-literal-types-and-enums.md) — kinds made of specific values (`"a" | "b"`), `as const`, and enum names used as types.

### When the checker says no

- [Retired type names: `any`, `void`, `unknown`](./04-retired-type-names.md) — the three spellings CP3 rejects on purpose, and what to write instead.
- [Resolving type errors](./05-resolving-type-errors.md) — a field guide to the real diagnostic codes (`CP3401`, `CP3411`, `CP3302`, …) and the fix each one is asking for.

## The two numeric vocabularies (preview)

Every CP3 package picks *one* way to spell numbers, in its `package.json`:

- `"typescript"` (the default): `number`, `string`, `boolean`. Everyday arithmetic.
- `"native"`: `i8`…`i128`, `u8`…`u128`, `isize`, `usize`, `f32`, `f64`, `bool`, `string` — fixed-width kinds with checked arithmetic and no implicit conversions.

This chapter teaches the default vocabulary. The [Native types chapter](../../07-native-types/00-overview.md) teaches the other one, including how values cross between packages that picked differently (the decimal-string rule).

## Choosing a type — a working checklist

Before writing an annotation, answer four questions:

1. Can this value be absent? If yes, which nothing — `| undefined`, `| null`, or both?
2. Is this ordinary arithmetic (`number`) or an exact fixed-width boundary (the native chapter)?
3. Is it a plain value, a list, a fixed tuple, a named shape, or a function?
4. Will another part of the program need to *prove* something about it (a guard, a narrowing check)?

## Recap

- A type is an enforced promise about a box's contents; inference writes the promise automatically, annotations write it explicitly — either way it is checked on every use.
- `undefined` (no value yet) and `null` (explicitly empty) are different kinds and never substitute for each other.
- Unions (`A | B`) spell "one of these kinds"; narrowing is how code proves which one, line by line.

Next lesson: [`number`](./01-primitive-types/01-number.md).
