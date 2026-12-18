---
title: Sorting and Rearranging Arrays
---
## What this lesson covers

This lesson puts a row **in order** and shuffles its boxes around: `sort` and `parallelSort` (in place), `toSorted` (a sorted copy), `reverse` and `toReversed`, plus CP3's two extra helpers `unique` and `shuffle`.

## The words in plain language

- To **sort** means to arrange items from smallest to largest (or by some rule you choose).
- A **comparator** is a callback that decides order between two items. In CP3 a comparator has a special shape: it takes two elements `(a, b)` and returns a **boolean** — `true` means "*a* should come before *b*". This is not the "negative / zero / positive number" shape used in JavaScript. Here, `(a, b) => a < b` means ordinary ascending order.
- **Stable** means: when two items compare equal, their original relative order is kept. CP3's sorts are stable.
- **In place** means the row itself is rearranged (mutating). A *copy* sort leaves the original alone.

## Sorting in place: `sort(comparator?)` and `parallelSort(comparator?)`

With no comparator, numbers sort numerically and text sorts alphabetically (byte by byte). Both methods rearrange the row itself, return the row, and are stable. Ties — where a comparator says "neither comes first" by answering `false` both ways — keep their original order.

```ts
import console from "std/console";

const scores = [30, 8, 21, 8];
scores.sort();
console.log(scores.join(",")); // 8,8,21,30 — ascending, in place
const names = ["Cy", "Ada", "Bo"];
names.sort();
console.log(names.join(",")); // Ada,Bo,Cy
const desc = [3, 1, 2];
desc.sort((a, b) => a > b); // true means "a before b": descending here
console.log(desc.join(",")); // 3,2,1
```

`parallelSort` behaves the same but may spread the work across several threads on large numeric or text rows. Small rows, and rows needing a general comparator, simply run the serial sort. Choose it for big rows when you do not need a custom rule; choose `sort` otherwise. There is no visible difference in the result.

> **Common pitfall — `sort()` gives you back the *same* row, rearranged.** Code like `const s = scores.sort()` does not protect `scores`; both names now point at the sorted row. If the original order matters later, use `toSorted()` (next section) or copy first with `slice()`.

> **Common pitfall — a comparator must be consistent.** It should answer the same way every time for the same pair, and effectively define an ordering. A comparator that flips answers randomly, or mutates the row while comparing, produces nonsense orderings. Keep comparators pure and simple: `(a, b) => a < b` and its reverse are usually all you need.

## Sorting a copy: `toSorted(comparator?)`

`toSorted` applies exactly the same ordering rules and returns a **new** sorted row; the original keeps its order.

```ts
import console from "std/console";

const scores = [30, 8, 21];
const ascending = scores.toSorted();
console.log(ascending.join(",")); // 8,21,30
console.log(scores.join(",")); // 30,8,21 — untouched
const descending = scores.toSorted((a, b) => a > b);
console.log(descending.join(",")); // 30,21,8
```

## Reversing: `reverse()` (in place) and `toReversed()` (copy)

```ts
import console from "std/console";

const row = [1, 2, 3];
row.reverse();
console.log(row.join(",")); // 3,2,1 — the row itself flipped
const original = [1, 2, 3];
const flipped = original.toReversed();
console.log(flipped.join(",")); // 3,2,1
console.log(original.join(",")); // 1,2,3 — untouched
```

## Removing runs of duplicates: `unique()`

`unique()` removes **adjacent** duplicates in place and returns the row. Adjacent is the key word: it only collapses repeats that sit side by side. It does not sort, and separated duplicates survive.

```ts
import console from "std/console";

const log = [1, 1, 2, 2, 2, 3, 1];
log.unique();
console.log(log.join(",")); // 1,2,3,1 — the final 1 is separated, so it stays
const cleaned = [5, 5, 7].toSorted(); // 5,5,7 — not a dedupe; shown for contrast
console.log(cleaned.join(",")); // 5,5,7
const sortedFirst = [3, 1, 3, 2, 1].toSorted();
sortedFirst.unique(); // now every duplicate is adjacent
console.log(sortedFirst.join(",")); // 1,2,3
```

The idiom for "all distinct values" is therefore: sort (or `toSorted`), then `unique()`. If you need first-seen order instead, walk the row with a `Set` imported from `std/collections` (see [Choosing a container](/language/05-values-and-objects/objects/01-object-literals)).

## Shuffling: `shuffle()`

`shuffle()` rearranges the row in place into a random order using a Fisher–Yates shuffle with a seeded pseudo-random generator, and returns the row.

```ts
import console from "std/console";

const deck = [1, 2, 3, 4, 5, 6];
deck.shuffle();
console.log(`${deck.length}`); // 6 — same items, unknown order
console.log(`${deck.includes(4)}`); // true — nothing lost or invented
```

> **Warning — `shuffle()` is for games and demos, not secrets.** It uses an ordinary pseudo-random generator. Never use it to pick tokens, keys, lottery winners with money attached, or anything an attacker should not predict.

## One combined example

```ts
import console from "std/console";

const scores = [9, 3, 9, 12, 3];
const sortedCopy = scores.toSorted();
console.log(sortedCopy.join(",")); // 3,3,9,9,12
console.log(scores.join(",")); // 9,3,9,12,3 — original order kept
sortedCopy.unique();
console.log(sortedCopy.join(",")); // 3,9,12
scores.sort((a, b) => a > b);
console.log(scores.join(",")); // 12,9,9,3,3 — in place, descending
console.log(scores.toReversed().join(",")); // 3,3,9,9,12
```

## How it works underneath

- The serial sort is a stable **TimSort** (it exploits runs of already-ordered items and keeps equal items in their original relative order). `parallelSort` splits large plain number/text rows across threads; anything it cannot parallelise falls back to the serial algorithm with your comparator.
- The default comparator is numeric for numbers and lexicographic (bytewise) for text — not locale-aware dictionary order. `"Z"` sorts before `"a"` because of byte values. If you need human alphabetical order, supply a comparator; note there is no built-in locale collation.
- A comparator is called many times, in an order you do not control. Never rely on call order, and never mutate anything inside it.

## Recap

1. `sort()` / `parallelSort()` rearrange the row itself and return it; `toSorted()` returns a sorted copy with identical rules.
2. The comparator returns a boolean: "should the first argument come before the second?" — `(a, b) => a < b` for ascending.
3. `reverse()` flips in place; `toReversed()` flips a copy.
4. `unique()` removes *adjacent* duplicates in place — sort first for full deduplication.
5. `shuffle()` randomises in place with a non-cryptographic generator.

Next lesson: [Slicing, Copying, and Joining Arrays](/language/05-values-and-objects/arrays/07-slicing-copying-and-joining-arrays) — making new rows safely, and turning a row into text.
