---
title: "Arrays and tuples as types"
---
## What this lesson covers

A list of values needs a kind too. This lesson teaches list and tuple *types* — how to spell `number[]`, `[number, string]`, and `Array<string>` — and the checker rules that come with them. Operations on lists (push, map, sort, spread) are taught in the values chapter; this lesson covers only naming and checking their kinds.

## The words in plain language

- An **array type** `T[]` means "a list whose every element is a `T`". `number[]` is a list of numbers; there is one element kind for the whole list.
- `Array<T>` is the same kind spelled as a generic name: `Array<number>` is identical to `number[]`. Both spellings are accepted everywhere an array type is accepted.
- A **tuple type** `[A, B, C]` means "a fixed-length sequence whose position 0 is an `A`, position 1 is a `B`, and so on". A tuple has a different kind per position, unlike an array's single element kind.
- A **union element type** `(number | string)[]` is the honest spelling for a list that deliberately mixes kinds element by element.

## The core pattern

```ts
import console from "std/console";

const ids: number[] = [3, 5, 8];
const labels: Array<string> = ["north", "south"];
const mixed: (number | string)[] = [1, "two", 3];
const point: [number, number] = [12, 8];

console.log(`${ids.length} ${labels[1]} ${mixed[1]} ${point[0]}`);
```

Expected output:

```text
3 south two 12
```

1. `number[]` and `Array<string>` are interchangeable spellings of the same kinds.
2. `mixed` needs its union written out. The un-annotated version, `let a = [1, "two"];`, is a compile error ("array literal mixes incompatible element types") — inference refuses to guess a union that was not declared.
3. `point` is a tuple: position 0 and position 1 are each checked as `number`. `[1, "a"]` against `[string, number]` is a type mismatch at two positions.

## Rules worth memorising

- **Empty lists need an annotation.** `const names: string[] = [];` — an empty literal contains no evidence about its element kind.
- **Every element is checked.** Pushing text into a `number[]` is a type mismatch, caught before the program runs.
- **Tuples are positional.** Destructuring a tuple (`const [x, y] = point;`) gives each name its position's kind — this is why tuple rest patterns can keep precise tail kinds. Destructuring itself is taught in [Destructuring](../../05-destructuring.md).
- **Spreading a general array into a fixed-arity call is accepted** (`add(...xs)` where `xs: number[]` feeds two `number` parameters). Spread *calls* are taught in [Functions](../../../02-functions/01-functions-and-closures/02-parameters.md); spread *values* are in the values chapter.
- A tuple type may appear anywhere an array type may, including as a return type: `function pair(): [number, string] { return [1, "a"]; }`.

## The `Array(n)` constructor, as a type matter

`Array(n)` builds a list of length `n` with no elements chosen yet. Because the compiler cannot infer an element kind from nothing, this form needs help, in one of two ways:

- an annotation that pins the element type, or
- a `.fill(...)` chain that supplies the element (the suite pins `Array(0).fill(1)` — length zero, element kind `number` supplied by the fill).

An un-annotated bare `const a = Array(3);` is rejected (`CP3401`, cannot infer the element type). Only value-like element kinds (numbers, text, booleans, unions of those) can be default-filled this way; element kinds that are references must be filled explicitly. The constructor's operations (including `new Array(...)` spellings) are taught in [Arrays](/language/04-values-and-objects/04-arrays); here, remember only: *length-first construction requires the element kind to be stated or filled*.

## The `readonly` qualifier — what it does today

`readonly number[]` and `readonly [number, number]` are accepted type spellings, and `readonly` may qualify only an array or tuple type (qualifying anything else is a type error at the spelling). Be precise about what it means in CP3 today: the qualifier is a *read-through marker* that the checker accepts and drops — there is no runtime representation difference, and CP3 does not track per-value mutability through it, so it does not by itself stop a write through some other binding. Write it to signal intent to readers (`function last(a: readonly number[]): number` — "this function only reads"), not as a lock. True write-protection for bindings is `const` (the label rule) plus the `as const` assertion taught in [Literal types and enums](./04-literal-types-and-enums.md).

## Common pitfalls

- **Forgetting the element annotation on `[]`.** Always spell `T[]` for an initially empty list.
- **Mixing kinds in an un-annotated literal.** `[1, "two"]` without `(number | string)[]` is an error by design.
- **Confusing `number[]` with `[number, number]`.** The first is any-length with one element kind; the second is exactly two numbers. Choose by meaning: "a bag of numbers" versus "one pair".
- **Expecting `readonly T[]` to freeze the list.** It is an intent marker in CP3 (see above); contents rules are the [Mutability](../../03-mutability.md) lesson's subject.

## Recap

- `T[]` ≡ `Array<T>`: one element kind, any length. `[A, B]`: fixed length, a kind per position.
- Empty lists and mixed lists must be annotated; tuples are checked position by position.
- `readonly` before an array/tuple type is accepted as a read-intent marker and dropped by the checker — it is not a freeze.

Next lesson: [Object shapes and interfaces](./02-object-shapes-and-interfaces.md).
