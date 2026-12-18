---
title: Transforming Arrays
---
## What this lesson covers

Transforming means walking every box in the row, doing something with each item, and collecting the results. This is the heart of everyday array work: change every number, keep only the passing rows, add everything up. The tools are `map`, `filter`, `flatMap`, `flat`, `forEach`, `reduce`, and `reduceRight`.

## The words in plain language

- A **callback** is a small function you hand to a method. The method calls it once per box.
- Every ordinary callback receives up to three things: the **value** of the current box, its **index**, and the **whole array**. You may declare any prefix of that list — `(x) => ...` alone is perfectly fine.
- An **arrow function** such as `(x) => x * 2` is the usual spelling for a callback: parameters in brackets, an arrow, then the expression to return. The parameter types are usually inferred from the element type, so you can write `(x) => x * 2` without annotating `x`.
- **Fold** (another word you will meet) means reducing a row down to one accumulated value, step by step.

## Changing every item: `map(callback)`

`map` applies the callback to each box and collects the returned values into a **new array**, in the same order. The original row is untouched. The new row's element type comes from what the callback returns.

```ts
import console from "std/console";

const prices = [10, 20, 30];
const doubled = prices.map((p) => p * 2);
console.log(doubled.join(",")); // 20,40,60
console.log(prices.join(",")); // 10,20,30 — original unchanged
const labels = prices.map((p, i) => `#${i}:${p}`);
console.log(labels.join(" ")); // #0:10 #1:20 #2:30 — index available too
```

## Keeping only some items: `filter(predicate)`

`filter` keeps the boxes whose predicate answers `true`, in order, into a new array. (A **predicate** is a callback that must return a boolean.) The element type stays the same, and the original is untouched.

```ts
import console from "std/console";

const scores = [8, 3, 10, 5, 9];
const passing = scores.filter((s) => s >= 6);
console.log(passing.join(",")); // 8,10,9
console.log(scores.join(",")); // 8,3,10,5,9 — unchanged
```

## Mapping with arrays, then flattening: `flatMap(callback)` and `flat(depth?)`

Sometimes the callback returns an *array* per item. `flatMap` maps and then squashes those inner arrays into one row, one level deep. The callback **must** return an array — returning a plain number is a compile error. `flat` does the squashing half on its own, for a row that already contains rows.

```ts
import console from "std/console";

const words = ["ab", "c"];
const pieces = words.flatMap((w) => [w.length, w.length * 10]);
console.log(pieces.join(",")); // 2,20,1,10 — each inner array spliced in
const nested = [[1], [2, 3], [4]];
console.log(nested.flat().join(",")); // 1,2,3,4 — one level by default
const deep = [[[1], [2]], [[3]]];
console.log(`${deep.flat().length}`); // 3 — still nested inside
console.log(deep.flat(2).join(",")); // 1,2,3 — depth 2 peels two layers
console.log([9].flat(0).join(",")); // 9 — depth 0 changes nothing
```

> **Common pitfall — `flat()` peels only one level by default.** The depth argument exists for deeper nesting; pass a literal number such as `flat(2)`. A computed (non-literal) depth is not peeled statically, so keep it a literal.

## `forEach(callback)`: visiting without building a result

`forEach` walks the row calling the callback for its **side effects** — printing, storing something elsewhere, updating a counter. It returns nothing (`undefined`), and whatever the callback returns is thrown away.

```ts
import console from "std/console";

const names = ["Ada", "Bo", "Cy"];
names.forEach((n, i) => {
  console.log(`${i}: ${n}`);
});
// 0: Ada
// 1: Bo
// 2: Cy
```

Use `forEach` when you are *visiting*. Use `map` when you are *building a new row*. A common first attempt is to `map` only to print; `forEach` expresses that intent directly.

## Combining everything into one value: `reduce` and `reduceRight`

`reduce` folds the row into a single **accumulator** value. The callback receives `(accumulator, value, index, array)`. You may supply an **initial value** (the starting accumulator); without one, the first element becomes the accumulator and folding starts from the second element.

- `reduce(callback, initial?)` folds **left to right**.
- `reduceRight(callback, initial?)` folds **right to left** (last element first).

```ts
import console from "std/console";

const scores = [8, 10, 9];
const total = scores.reduce((acc, x) => acc + x, 0);
console.log(`${total}`); // 27
const longest = ["ash", "maple", "oak"].reduce(
  (acc, w) => (w.length > acc.length ? w : acc),
  "",
);
console.log(longest); // maple
// Right-to-left matters when order matters, e.g. building text backwards:
const built = ["a", "b", "c"].reduceRight((acc, x) => acc + x, "");
console.log(built); // cba
// Without an initial value, the first element seeds the fold:
console.log(`${[1, 2, 3, 4].reduce((acc, x) => acc * x)}`); // 24 — seeds with 1
```

> **Common pitfall — `reduce` with no initial value on an empty row is a hard error.** There is no first element to seed from, so the program fails at run time. If the row might be empty, always pass an initial value: `[].reduce(f, 0)` safely returns `0`. The same rule applies to `reduceRight` (which seeds from the *last* element).

## One combined example

```ts
import console from "std/console";

const raw = [3, 8, 5, 12, 7];
const big = raw.filter((x) => x >= 6);
console.log(big.join(",")); // 8,12,7
const scaled = big.map((x) => x * 10);
console.log(scaled.join(",")); // 80,120,70
const total = scaled.reduce((acc, x) => acc + x, 0);
console.log(`${total}`); // 270
console.log(raw.join(",")); // 3,8,5,12,7 — the source row never changed
```

## How callbacks are typed

- Inline arrows receive the element type automatically: in `scores.filter((s) => s >= 6)` on a `f64[]`, `s` is a `f64`, and `s >= 6` yields a `bool`, as `filter` requires.
- A named function works too, as long as its parameters are a prefix of `(value, index, array)` — or `(accumulator, value, index, array)` for `reduce`. `map`'s result element type is whatever the callback returns; `flatMap`'s callback must return an array.
- The compiler may fuse a pure `map` → `filter` → `reduce` chain into a single pass when every callback is provably side-effect free. The results are identical either way; this is purely a speed detail.

## Loops instead of method chains

Each of these methods allocates a fresh row. In a tight inner loop over a huge array, a hand-written `for` loop that accumulates directly can beat a chain of intermediate arrays. The methods remain the clearest expression of intent — reach for the loop when measurement, not taste, says so.

## Recap

1. `map` changes every item into a new row; `filter` keeps only the passing items; neither touches the original.
2. `flatMap` maps to arrays and flattens one level; `flat(depth?)` flattens an already-nested row (one level unless a literal depth is given).
3. `forEach` visits for side effects and returns nothing.
4. `reduce`/`reduceRight` fold to one value; without an initial value the first (or last) element seeds the fold — and an empty row is then an error. Pass an initial value when emptiness is possible.

Next lesson: [Sorting and Rearranging Arrays](/language/05-values-and-objects/arrays/06-sorting-and-rearranging-arrays) — putting the row in order, reversing it, removing adjacent duplicates, and shuffling.
