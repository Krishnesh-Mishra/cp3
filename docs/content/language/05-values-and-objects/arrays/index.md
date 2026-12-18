---
title: Arrays
---
## What this chapter covers

The containers programs reach for daily, in one chapter: **arrays** (numbered rows), **tuples** (fixed-position rows), and **typed arrays** (fixed-kind numeric rows over raw storage).

An **array** is a line of boxes in a row. Each box holds one value, and every box has a **position number** called an **index**. The first box is number `0`, the next is `1`, then `2`, and so on. We count from `0`, not from `1`, because the index really means "how many steps from the start". A row with boxes at indexes `0`, `1`, and `2` has **length** `3`.

```ts
import console from "std/console";

const scores: f64[] = [8, 10, 9];
console.log(scores[0]); // 8 — box 0
console.log(scores[2]); // 9 — box 2
console.log(scores.length); // 3 — how many boxes are in use
```

Three facts to carry through this whole chapter:

1. An array in CP3 always has one **element type** — the kind of value its boxes may hold. The annotation at the end, like the `f64[]` in the example, says "an array whose boxes hold numbers". The compiler checks every value you put in.
2. An array is a **reference**, not a bag of loose copies. When you write `const alias = scores`, both names point at the *same row of boxes*. Change one, and the other sees the change. (This is explained step by step in [Creating and Indexing Arrays](/language/05-values-and-objects/arrays/02-creating-and-indexing-arrays).)
3. `const` stops you from pointing the *name* at a new row. It does **not** stop you from changing the boxes inside the row. That is why `scores.push(11)` is legal on a `const` array.

## The one habit that prevents most array mistakes

Every array operation falls into one of two families. Learn to ask, for every method, *"does this change the original, or does it hand me a new array?"*

- **Changes the row itself** (called *mutating* — the row you already have is altered): `push`, `pop`, `shift`, `unshift`, `splice`, `fill`, `sort`, `reverse`, `copyWithin`, `unique`, `shuffle`.
- **Hands back a new row** (the original is untouched): `slice`, `concat`, `map`, `filter`, `flatMap`, `flat`, `toSorted`, `toReversed`, `toSpliced`, `with`, `keys`, `values`, `entries`.

Data loss commonly results from assuming the second family when a method belongs to the first. For example, `scores.sort()` does not give you a sorted copy — it sorts *your* scores and hands back the same row. If you still need the original order, use `toSorted()` instead. Each lesson marks its methods clearly.

## Choosing a container

| Your data is… | Use | Why |
| --- | --- | --- |
| An ordered row you index by position | `T[]` | Position access, `length`, the array lessons below |
| Key → value pairs with run-time keys | `Map<K, V>` — import from `std/collections` | Lookup, insertion-order iteration, presence checks |
| A set of distinct values | `Set<T>` — import from `std/collections` | Membership tests without duplicates |
| Fixed-width numbers / binary layouts | typed arrays | Exact element widths and conversions ([Typed Arrays](/language/05-values-and-objects/arrays/08-typed-arrays)) |
| Raw bytes and encoding conversion | `Buffer` | Byte strings, transcoding ([Buffers, Blobs, and Files](/language/14-buffers-and-binary-data)) |

Choosing by the *shape of the question* ("where is it?" → array; "what goes with this key?" → Map; "have I seen it?" → Set) avoids most container bugs.

Note where the containers live: **`T[]` arrays, typed arrays, and `Buffer` are language built-ins**, but Maps, Sets, and the other collections are **standard-library types** — import them from `std/collections` (for example, `import { Map } from "std/collections";`); see the standard library's [Collections chapter](/standard-library/12-collections).

## The map of this chapter

| Lesson | What it teaches |
| --- | --- |
| [Arrays and Tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples) | Array and tuple *types*: `T[]`, `Array<T>`, `[A, B]`, annotations for empty and mixed rows, and `readonly` spellings |
| [Creating and Indexing Arrays](/language/05-values-and-objects/arrays/02-creating-and-indexing-arrays) | Building arrays (`[1, 2, 3]`, `Array.of`, `Array.from`, `new Array(n)`), reading a box with `arr[i]`, asking `length`, and the safe reader `at(i)` |
| [Adding and Removing Array Elements](/language/05-values-and-objects/arrays/03-adding-and-removing-array-elements) | `push`, `unshift`, `pop`, `shift`, `splice`, `fill`, `copyWithin` — operations that change the row itself |
| [Searching Arrays](/language/05-values-and-objects/arrays/04-searching-arrays) | `includes`, `indexOf`, `lastIndexOf`, `binarySearch`, and the "ask each box a question" methods `find`, `findIndex`, `some`, `every` |
| [Transforming Arrays](/language/05-values-and-objects/arrays/05-transforming-arrays) | `map`, `filter`, `flatMap`, `forEach`, `reduce`, `reduceRight`, `flat` — walking every box with a small callback function |
| [Sorting and Rearranging Arrays](/language/05-values-and-objects/arrays/06-sorting-and-rearranging-arrays) | `sort`, `parallelSort`, `toSorted`, `reverse`, `toReversed`, `unique`, `shuffle` |
| [Slicing, Copying, and Joining Arrays](/language/05-values-and-objects/arrays/07-slicing-copying-and-joining-arrays) | `slice`, `concat`, `toSpliced`, `with`, `keys`, `values`, `entries`, `join` — making new rows without touching the old one |
| [Typed Arrays](/language/05-values-and-objects/arrays/08-typed-arrays) | The fixed-element-kind family (`Int32Array` …, `ArrayBuffer`, `DataView`) for binary layouts |

## Recap

- An array is a numbered row of boxes; indexes start at `0`; `length` counts the boxes in use.
- Every array has one element type, and the compiler enforces it.
- Names point at the shared row — copying a name does not copy the boxes.
- Always ask whether a method changes the row or returns a new one.

Next lesson: [Arrays and Tuples](/language/05-values-and-objects/arrays/01-arrays-and-tuples).
