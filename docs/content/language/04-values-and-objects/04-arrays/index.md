---
title: "Arrays"
---
An **array** is a line of boxes in a row. Each box holds one value, and every box has a **position number** called an **index**. The first box is number `0`, the next is `1`, then `2`, and so on. We count from `0`, not from `1`, because the index really means "how many steps from the start".

For example, a row with boxes at indexes `0`, `1`, and `2` has **length** `3`: three boxes are in use.

```ts
import console from "std/console";

const scores: number[] = [8, 10, 9];
console.log(scores[0]); // 8 — box number 0
console.log(scores[2]); // 9 — box number 2
console.log(scores.length); // 3 — how many boxes are in use
```

Three facts to carry through this whole chapter:

1. An array in CP3 always has one **element type** — the kind of value its boxes may hold. The annotation at the end, like the `number[]` in the example, says "an array whose boxes hold numbers". The compiler checks every value you put in.
2. An array is a **reference**, not a bag of loose copies. When you write `const alias = scores`, both names point at the *same row of boxes*. Change one, and the other sees the change. (This is explained step by step in [Creating, reading, and length](./01-creating-and-indexing.md).)
3. `const` stops you from pointing the *name* at a new row. It does **not** stop you from changing the boxes inside the row. That is why `scores.push(11)` is legal on a `const` array.

## The map of this chapter

An array has more than thirty operations. Learning them one at a time, in the order you will actually reach for them, is faster than one long list. This chapter is split into six short lessons:

| Lesson | What it teaches |
| --- | --- |
| [Creating, reading, and length](./01-creating-and-indexing.md) | Building arrays (`[1, 2, 3]`, `Array.of`, `Array.from`, `new Array(n)`), reading a box with `arr[i]`, asking `length`, and the safe reader `at(i)` |
| [Adding and removing](./02-adding-and-removing.md) | `push`, `unshift`, `pop`, `shift`, `splice`, `fill`, `copyWithin` — operations that change the row itself |
| [Searching](./03-searching.md) | `includes`, `indexOf`, `lastIndexOf`, `binarySearch`, and the "ask each box a question" methods `find`, `findIndex`, `some`, `every` |
| [Transforming](./04-transforming.md) | `map`, `filter`, `flatMap`, `forEach`, `reduce`, `reduceRight`, `flat` — walking every box with a small callback function |
| [Sorting and rearranging](./05-sorting-and-rearranging.md) | `sort`, `parallelSort`, `toSorted`, `reverse`, `toReversed`, `unique`, `shuffle` |
| [Slicing, copying, and joining](./06-slicing-copying-and-joining.md) | `slice`, `concat`, `toSpliced`, `with`, `keys`, `values`, `entries`, `join` — making new rows without touching the old one |

## The one habit that prevents most array mistakes

Every array operation falls into one of two families. Learn to ask, for every method, *"does this change the original, or does it hand me a new array?"*

- **Changes the row itself** (called *mutating* — the row you already have is altered): `push`, `pop`, `shift`, `unshift`, `splice`, `fill`, `sort`, `reverse`, `copyWithin`, `unique`, `shuffle`.
- **Hands back a new row** (the original is untouched): `slice`, `concat`, `map`, `filter`, `flatMap`, `flat`, `toSorted`, `toReversed`, `toSpliced`, `with`, `keys`, `values`, `entries`.

Data loss commonly results from assuming the second family when a method belongs to the first. For example, `scores.sort()` does not give you a sorted copy — it sorts *your* scores and hands back the same row. If you still need the original order, use `toSorted()` instead. Each lesson marks its methods clearly.

## Choosing your operation: a quick guide

| You want to… | Reach for |
| --- | --- |
| Add one item at the end | `push` |
| Take the last item off | `pop` |
| Check whether an item exists | `includes` |
| Find where an item sits | `indexOf` |
| Change every item | `map` |
| Keep only some items | `filter` |
| Combine all items into one value (a total, a joined text) | `reduce`, or `join` for text |
| Put items in order | `sort` (in place) or `toSorted` (copy) |
| Turn the row into text like `"8,10,9"` | `join(",")` |
| Copy part of the row | `slice` |

## Recap

- An array is a numbered row of boxes; indexes start at `0`; `length` counts the boxes in use.
- Every array has one element type, and the compiler enforces it.
- Names point at the shared row — copying a name does not copy the boxes.
- Always ask whether a method changes the row or returns a new one.

Next lesson: [Creating, reading, and length](./01-creating-and-indexing.md) — how to build a row, read one box safely, and why reading a box that does not exist is an error you can catch, while `at()` politely answers `undefined`.
