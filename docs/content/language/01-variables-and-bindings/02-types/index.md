---
title: "Kinds of values (types)"
---
## What this lesson covers

Creating a labelled box (a **binding**) and moving its value are covered in the preceding lessons. This chapter answers the next question: *what kinds of values may a box hold, and how does the compiler stop the wrong kind from being placed in it?* That kind is its **type**.

The chapter covers the following:

1. Name the everyday value kinds: `f64`, `string`, `bool`, `undefined`, and `null`.
2. Read a **union** type (`f64 | undefined`) and use the guards that make unions safe to use (**narrowing**).
3. Describe lists, tuples, object shapes, and function shapes *as types* — operations on those values are covered in later chapters; this chapter covers spelling and checking the kinds.
4. Fix the type errors that occur in practice, using the compiler's own diagnostic codes.

## The words in plain language

- A **type** is the kind of a value: the promise about what may sit in a box. `string` means text; `f64` means a floating-point number; `bool` means `true` or `false`.
- **Inference** is the compiler working a type out from the first value, so the kind need not be written explicitly. `let count = 0;` infers `count: f64`. Inference fills in the note — it never removes it. Once recorded, the type guards every later assignment.
- An **annotation** is the type written explicitly (`let count: f64 = 0;`). Annotations are required exactly where inference has nothing to work from: an absent starting value, an empty list, or a deliberate union.
- A **union** (`A | B`) means "one of these kinds". `f64 | undefined` means "a number, or nothing yet". The vertical bar is pronounced "or".
- Two different "nothing" values exist, on purpose:
  - `undefined` — *no value (yet)*: a `let x;` start, or an omitted optional argument.
  - `null` — an *explicit* nothing: a value deliberately set to "empty" by the program.
  They are not interchangeable: a `f64 | undefined` box refuses `null`, and vice versa. The [undefined and null lesson](./01-primitive-types/04-undefined-and-null.md) explains when to use each.
- `object` is CP3's spelling for "an untyped value": the box stores whatever the initializer holds, and in return offers *no* named fields. It is covered in the [retired type names lesson](./04-retired-type-names.md) as the legal replacement for the banned `unknown`/`any` spellings.

## The everyday kinds, at a glance

| Type | Means | Example binding |
| --- | --- | --- |
| `f64` | A 64-bit floating-point value (fractions included) | `let price: f64 = 12.5;` |
| `string` | Text | `const name: string = "Mira";` |
| `bool` | `true` or `false` | `let ready: bool = false;` |
| `undefined` | No value yet | `let x: f64 \| undefined = undefined;` |
| `null` | Explicitly empty | `let x: string \| null = null;` |
| `object` | Untyped stored value; no fields offered | `let data: object = response;` |

The checker uses these kinds *before* a program runs. `let mode = "safe"; mode = "fast";` is fine (same kind), while the next line, `mode = 3;`, is a compile error — not because `let` is strict about any particular intention, but because the recorded kind is enforced on every assignment.

## The map of this chapter

### The primitive kinds (one lesson each)

- [`f64`](./01-primitive-types/01-number.md) — the everyday numeric kind: fractions, division, literal spellings (`0x`, `0b`, `_` separators), and the exact-integer boundary every programmer must respect.
- [`string`](./01-primitive-types/02-string.md) — text as a *kind*: literals, template literals, and the one encoding fact (UTF-8) that differs from JavaScript behaviour. String *operations* live in the values chapter.
- [`bool`](./01-primitive-types/03-boolean.md) — `true`/`false`, conditions, and CP3's ban on numeric conditions.
- [`undefined` and `null`](./01-primitive-types/04-undefined-and-null.md) — the two nothings, optionality, and the `??` fallback operator.

### Inference and unions

- [Inference and annotation](./02-inference-and-unions/01-inference-and-annotation.md) — when the compiler fills in the note, when it must be written, and how integer literals widen.
- [Nullable and union types](./02-inference-and-unions/02-nullable-and-union-types.md) — spelling "or" types, optional parameters, optional chaining (`?.`), and the nullish fallback (`??`).
- [Type narrowing](./02-inference-and-unions/03-type-narrowing.md) — how a proven check ("it is not `undefined` here") permits a union value to be used safely on the next line.

### When the checker says no

- [Retired type names: `any`, `void`, `unknown`](./04-retired-type-names.md) — the three spellings CP3 rejects on purpose, and what to write instead.
- [Resolving type errors](./05-resolving-type-errors.md) — a field guide to the real diagnostic codes (`CP3401`, `CP3411`, `CP3302`, …) and the fix each one is asking for.

### Composite kinds (spellings and checks) — read these with the objects chapter

These spellings name the kinds of lists and objects. Everything here is taught in full, but the gentler reading order is to meet the values first in [Lists, text, objects and classes](../../04-values-and-objects/index.md) and come back here for the formal spellings — or read straight through now if you prefer kinds first.

- [Arrays and tuples](./03-composite-types/01-arrays-and-tuples.md) — list kinds (`f64[]`) and fixed-position kinds (`[f64, string]`), as *types*. Operations are in the values chapter.
- [Object shapes and interfaces](./03-composite-types/02-object-shapes-and-interfaces.md) — named record shapes, required and optional fields, extra-field rules, and index signatures.
- [Function types and aliases](./03-composite-types/03-function-types-and-aliases.md) — describing a function as a kind, and giving any kind a reusable nickname with `type`.
- [Literal types and enums](./03-composite-types/04-literal-types-and-enums.md) — kinds made of specific values (`"a" | "b"`), `as const`, and enum names used as types.

## The two numeric vocabularies (preview)

Every CP3 package picks *one* way to spell numbers, in its `package.json`:

CP3 uses native scalar types in every file and package. Integer literals widen from `i32`; fractional literals default to `f64`. Numeric conversions are checked and explicit.

This chapter teaches the default vocabulary. The [Numbers, precisely (native types) chapter](../../07-native-types/index.md) teaches the other one, including how values cross between packages that picked differently (the decimal-string rule).

## Choosing a type — a working checklist

Before writing an annotation, answer four questions:

1. Can this value be absent? If yes, which nothing — `| undefined`, `| null`, or both?
2. Is this ordinary arithmetic (`f64`) or an exact fixed-width boundary (the native chapter)?
3. Is it a plain value, a list, a fixed tuple, a named shape, or a function?
4. Will another part of the program need to *prove* something about it (a guard, a narrowing check)?

## Recap

- A type is an enforced promise about a box's contents; inference writes the promise automatically, annotations write it explicitly — either way it is checked on every use.
- `undefined` (no value yet) and `null` (explicitly empty) are different kinds and never substitute for each other.
- Unions (`A | B`) spell "one of these kinds"; narrowing is how code proves which one, line by line.

Next lesson: [`f64`](./01-primitive-types/01-number.md).
