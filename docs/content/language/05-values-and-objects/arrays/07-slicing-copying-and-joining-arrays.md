---
title: Slicing, Copying, and Joining Arrays
---
## What this lesson covers

The final array lesson: how to **copy** part or all of a row without touching the original (`slice`, `concat`, `toSpliced`, `with`), how to see a row as **indexes, values, or pairs** (`keys`, `values`, `entries`), and how to **join** a row into one line of text.

## The words in plain language

- A **slice** is a contiguous chunk: "from box *start* up to box *end*, not including *end*". Slices are written `[start, end)`.
- A **copy** here is *shallow*: the new row gets its own boxes holding the same values. If a value is itself an object or array, both rows point at that same inner object — the boxes are copied, the contents are shared (see [Arrays and object literals](/language/05-values-and-objects/objects/01-object-literals) on aliasing).
- **Negative positions count from the end**: `-1` is the last box, `-2` the one before it. Positions are *clamped* into range instead of raising errors — asking for more than exists simply gives you what exists.

## Copying a range: `slice(start?, end?)`

`slice` returns a new row with the boxes from `start` (default `0`) up to `end` (default: the end), not including `end`. The original is untouched. `slice()` with no arguments is the standard way to make a full shallow copy.

```ts
import console from "std/console";

const row = [10, 20, 30, 40, 50];
console.log(row.slice(1, 4).join(",")); // 20,30,40 — boxes 1,2,3
console.log(row.slice(-2).join(",")); // 40,50 — last two
console.log(row.slice(2).join(",")); // 30,40,50 — from 2 to the end
console.log(row.slice().join(",")); // 10,20,30,40,50 — a full copy
console.log(row.join(",")); // 10,20,30,40,50 — original never changes
```

## Joining rows together: `concat(...items)`

`concat` returns a new row: this row's items followed by each argument in order. Array arguments are *spread* — their items are spliced in one level, not nested. Single items are appended as one box. The original is untouched.

```ts
import console from "std/console";

const a = [1, 2];
console.log(a.concat([3, 4], 5).join(",")); // 1,2,3,4,5
console.log(a.join(",")); // 1,2 — untouched
```

## The copy-first edit pair: `toSpliced(start, deleteCount, ...items)` and `with(index, value)`

`toSpliced` is `splice` (from [Adding and Removing Array Elements](/language/05-values-and-objects/arrays/03-adding-and-removing-array-elements)) without the mutation: it returns a new row with the removal/insertion applied and leaves the original exactly as it was. `with` returns a new row with one box replaced; a negative index counts from the end.

```ts
import console from "std/console";

const row = [10, 20, 30, 40];
console.log(row.toSpliced(1, 2, 99).join(",")); // 10,99,40
console.log(row.join(",")); // 10,20,30,40 — untouched
console.log(row.with(0, 99).join(",")); // 99,20,30,40
console.log(row.with(-1, 7).join(",")); // 10,20,30,7
console.log(`${row.with(99, 7).join(",")}`); // 10,20,30,40 — see the common pitfall below
```

> **CP3 difference — `with()` past the end does not throw.** In JavaScript, `with(99, x)` is a RangeError. In CP3 the copy is simply returned unchanged when the index is out of range. Do not rely on an exception to catch a bad index here; check the index yourself.

## Seeing the row three ways: `keys()`, `values()`, `entries()`

- `keys()` returns a fresh `f64[]` of the indexes: `[0, 1, 2, …]`.
- `values()` returns a fresh copy of the items themselves.
- `entries()` returns fresh `[index, value]` pairs — a row of two-item rows.

All three are eager, concrete arrays (not lazy views), and mutating what they return never affects the original row.

```ts
import console from "std/console";

const row = ["a", "b", "c"];
console.log(row.keys().join(",")); // 0,1,2
console.log(row.values().join(",")); // a,b,c
const e = row.entries();
console.log(`${e.length}`); // 3
console.log(`${e[0][0]}:${e[0][1]}`); // 0:a
console.log(`${e[2][0]}:${e[2][1]}`); // 2:c
```

## Turning a row into text: `join(separator?)`

`join` converts each item to text and stitches them together with the separator between neighbours — never before the first or after the last. With no argument the separator is a comma. It returns a `string` and never changes the row. Numbers print the way `String(x)` prints them; a nested row prints with commas.

```ts
import console from "std/console";

const row = [8, 10, 9];
console.log(row.join(",")); // 8,10,9
console.log(row.join()); // 8,10,9 — comma by default
console.log(row.join(" + ")); // 8 + 10 + 9
console.log(row.join("")); // 8109 — empty separator
console.log([1, [2, 3]].join(",")); // 1,2,3 — nested rows join with commas
console.log([].join(",")); // (empty line)
console.log(row.join(",")); // 8,10,9 — row unchanged
```

`join` is also the standard way to *display* an array while learning, which is why every example in this chapter uses it: there is no reliable "print the whole row at once" spelling.

## One combined example

```ts
import console from "std/console";

const row = [5, 9, 2, 7];
const edited = row.slice(1).with(0, 100).concat([42]);
console.log(edited.join(",")); // 100,2,7,42
console.log(row.join(",")); // 5,9,2,7 — original intact throughout
console.log(row.toSpliced(0, 1, 1).join(",")); // 1,9,2,7
console.log(row.keys().join(",")); // 0,1,2,3
console.log(`total boxes: ${edited.length}`); // total boxes: 4
```

## Recap

1. `slice(start?, end?)` copies `[start, end)` into a new row; negatives count from the end; out-of-range positions clamp.
2. `concat` builds a new row, spreading array arguments one level.
3. `toSpliced` is the non-mutating `splice`; `with` is the non-mutating single-box replacement — and unlike JavaScript, an out-of-range `with` returns the copy unchanged.
4. `keys()` / `values()` / `entries()` hand back fresh ordinary arrays.
5. `join(separator?)` renders the row as text; the default separator is a comma.

The regular-array surface is now complete. Next chapter: [Strings](/language/05-values-and-objects/strings) — text has its own length, its own indexing pitfalls, and its own set of operations.
