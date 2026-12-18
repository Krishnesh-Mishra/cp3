---
title: Searching Arrays
---
## What this lesson covers

Searching means asking a question about the row: *Is this item in there? Where is it? Does every item pass a check?* This lesson covers two families:

1. **Value searches** — you name the exact item (`includes(9)`, `indexOf(9)`).
2. **Question searches** — you give each box a yes/no test (a **predicate**, meaning "a function that answers true or false") and the method walks the row asking it (`find`, `some`, `every`, and friends).

## The words in plain language

- A **predicate** (say "pred-ih-kit") is a small function that looks at one item and answers `true` or `false`. Example: `(x) => x > 5` asks "is this number bigger than five?"
- A **callback** is a function you hand to a method for it to call. The predicate *is* a callback.
- The sentinel value `-1` means "not found" for the position-returning searches. There is no box at position `-1` in a forward search, so `-1` is a safe, unmistakable "absent" answer.

## Value searches: `includes`, `indexOf`, `lastIndexOf`

- `includes(value, fromIndex?)` answers `true` if an equal item occurs at or after `fromIndex` (default: from the start).
- `indexOf(value, fromIndex?)` returns the **first** matching position, or `-1`.
- `lastIndexOf(value, fromIndex?)` returns the **last** matching position, or `-1`. A negative `fromIndex` counts back from the end.

```ts
import console from "std/console";

const row = [10, 20, 30, 20];
console.log(`${row.includes(20)}`); // true
console.log(`${row.includes(99)}`); // false
console.log(`${row.indexOf(20)}`); // 1 — first match
console.log(`${row.indexOf(20, 2)}`); // 3 — first match at or after index 2
console.log(`${row.lastIndexOf(20)}`); // 3 — last match
console.log(`${row.indexOf(99)}`); // -1 — absent
console.log(`${row.includes(20, -2)}`); // true — search starts 2 boxes from the end
```

Two exactness notes:

- Equality for numbers follows the JavaScript *SameValueZero* rule: `NaN` finds `NaN`, and `+0` and `-0` count as equal. For text and booleans it is ordinary equality. The searched value must match the element type — `row.includes("20")` on a `f64[]` is a compile error, not a quiet `false`.
- These searches scan one box at a time, count `0, 1, 2, …`, and stop at the first hit. On a very large row searched very often, that linear scan is the cost to watch (see *What a search costs* below).

## Searching a sorted row: `binarySearch(target)`

If the row is already sorted in ascending order (smallest first), `binarySearch` finds the item by repeatedly halving the remaining range — like looking a word up in a dictionary instead of reading every page. It returns the matching position, or `-1` if the item is absent.

```ts
import console from "std/console";

const sorted = [5, 9, 14, 22, 31];
console.log(`${sorted.binarySearch(14)}`); // 2
console.log(`${sorted.binarySearch(15)}`); // -1 — absent
```

> **Common pitfall — `binarySearch` demands a sorted row.** The method assumes ascending order and does not check your work in release builds (a debug build complains loudly). On an unsorted row the answer is meaningless. Sort first if you are not sure:
> `scores.sort();` then `binarySearch`. If duplicates exist, it returns the *first* of the equal boxes.

## Question searches: `find`, `findLast`, `findIndex`, `findLastIndex`

Give one of these a predicate, and it walks the row asking your question box by box:

- `find(pred)` → the **first item** for which `pred` is true, or `undefined` if none.
- `findLast(pred)` → the **last** such item, or `undefined`.
- `findIndex(pred)` → the position of the first match, or `-1`.
- `findLastIndex(pred)` → the position of the last match, or `-1`.

```ts
import console from "std/console";

const temps = [12, 30, 8, 25];
console.log(`${temps.find((t) => t > 20)}`); // 30 — first warm day
console.log(`${temps.findLast((t) => t > 20)}`); // 25 — last warm day
console.log(`${temps.findIndex((t) => t > 20)}`); // 1
console.log(`${temps.findIndex((t) => t > 99)}`); // -1 — none match
console.log(`${temps.find((t) => t > 99)}`); // undefined — none match
```

The predicate may also ask for the box's **index** and the **whole row**: `(value, index, array) => ...`. You may declare any prefix of that list — just `(value)` is fine.

## Whole-row questions: `some` and `every`

- `some(pred)` answers `true` if **at least one** box passes (`false` on an empty row).
- `every(pred)` answers `true` if **every** box passes (`true` on an empty row — there is no counterexample).

Both stop early: `some` stops at the first `true`, `every` at the first `false`. Boxes after that point are never asked. (Side effects inside the predicate therefore happen only up to the stopping point — keep predicates pure if that surprises you.)

```ts
import console from "std/console";

const temps = [12, 30, 8, 25];
console.log(`${temps.some((t) => t > 28)}`); // true — 30 qualifies
console.log(`${temps.every((t) => t > 5)}`); // true — all four qualify
console.log(`${temps.every((t) => t > 10)}`); // false — 8 fails
const none: f64[] = [];
console.log(`${none.some((t) => t > 0)}`); // false
console.log(`${none.every((t) => t > 0)}`); // true — vacuously
```

## One combined example

```ts
import console from "std/console";

const scores = [8, 10, 9, 10, 3];
console.log(`${scores.includes(10)}`); // true
console.log(`${scores.indexOf(10)}`); // 1
console.log(`${scores.lastIndexOf(10)}`); // 3
console.log(`${scores.findIndex((s) => s < 5)}`); // 4
console.log(`${scores.find((s) => s < 5)}`); // 3
console.log(`${scores.some((s) => s === 3)}`); // true
console.log(`${scores.every((s) => s >= 3)}`); // true
const ordered = [3, 8, 9, 10, 10];
console.log(`${ordered.binarySearch(9)}`); // 2
```

## How to choose

| You want… | Use | Answer when absent |
| --- | --- | --- |
| "Is it in there at all?" | `includes(value)` | `false` |
| "Where is the first one?" | `indexOf(value)` | `-1` |
| "Where is the last one?" | `lastIndexOf(value)` | `-1` |
| "First item passing my test?" | `find(pred)` | `undefined` |
| "First position passing my test?" | `findIndex(pred)` | `-1` |
| "Does at least one pass?" | `some(pred)` | `false` |
| "Does everything pass?" | `every(pred)` | `false` (unless the row is empty) |
| Fast lookup in a sorted row | `binarySearch(value)` | `-1` |

## What a search costs

`includes`, `indexOf`, and the predicate walks visit boxes one by one — their cost grows in direct proportion to the row length. `binarySearch` on a sorted row visits roughly the *log* of the length (a row of a million needs about twenty steps). If a program searches the same large row in a hot loop, sorting once and switching to `binarySearch`, or restructuring around a `Map` lookup, is the usual fix — measure before optimising.

## Recap

1. Value searches (`includes`, `indexOf`, `lastIndexOf`) take the exact item; position answers use `-1` for "absent".
2. `binarySearch` is fast but only meaningful on an ascending-sorted row.
3. Predicate searches (`find`, `findIndex`, `some`, `every`, and the `…Last` variants) walk the row asking your yes/no question, with early exit.
4. `find` answers `undefined` when nothing matches; `findIndex` answers `-1`. Do not mix the two up.

Next lesson: [Transforming Arrays](/language/05-values-and-objects/arrays/05-transforming-arrays) — `map`, `filter`, `reduce`, and how a callback walks every box to build a new row.
