---
title: The for Loop
---
## What this lesson covers

The counted `for` loop repeats a block a planned number of times, driven by a counter you control. It is the loop of choice when the trip count is known in advance — "do this for indexes `0` through `length - 1`", "repeat ten times".

## The words in plain language

- An **iteration** is one pass through the loop body.
- The **initializer** is the setup written before the first test (`let index = 0`) — it runs **once**.
- The **condition** is the `bool` test checked **before every iteration**. When it becomes `false`, the loop stops.
- The **update** is the step written after the condition (`index = index + 1`) — it runs **after each iteration** (and after `continue`; see [Break, continue, and labels](/language/07-control-flow/loops/05-break-continue-and-labels)).
- The **counter** is the variable the three parts share, usually named `index` or `i`.

## The shape, and the order things happen

```ts
import console from "std/console";

for (let index = 0; index < 10; index = index + 1) {
  console.log(index);
}
// 0 1 2 … 9 — ten iterations; the condition fails at index === 10
```

Read one iteration as a four-step dance: **test → body → update → test → body → update …** The initializer runs once before the first test. `index++` is accepted as shorthand for `index = index + 1`.

## The condition part: numbers banned, comparisons written out

Like `if`, the `for` condition may not be a bare number (`CP3809`) — write the comparison. `index < items.length` is the classic form because it tracks the array length as the array changes:

```ts
import console from "std/console";

const items = ["a", "b", "c"];
for (let i = 0; i < items.length; i = i + 1) {
  console.log(`${i}:${items[i]}`); // 0:a  1:b  2:c
}
```

## Scope and the per-iteration binding

A `let` declared in the initializer is scoped to the loop — it does not exist before or after. Crucially, **each iteration gets a fresh binding**: a closure (a function value) created inside the body captures *that iteration's* counter, not one shared variable that ends at the final value. (Closures themselves are covered in [Functions](/language/08-functions-and-closures).)

```ts
import console from "std/console";

const fns: (() => f64)[] = [];
for (let i = 0; i < 3; i = i + 1) {
  fns.push(() => i);
}
console.log(`${fns[0]()} ${fns[1]()} ${fns[2]()}`); // 0 1 2 — each closure kept its own i
```

Parts may also be omitted: `for (;;)` loops forever until a `break` (see [Break, continue, and labels](/language/07-control-flow/loops/05-break-continue-and-labels)); an omitted initializer reuses a variable declared earlier. A `const` initializer is not useful in a counted loop, because the update would reassign it.

## One combined example

```ts
import console from "std/console";

const scores = [8, 10, 9];
let total = 0;
for (let i = 0; i < scores.length; i = i + 1) {
  total = total + scores[i];
}
console.log(`${total}`); // 27

// Counting down works the same way — just flip the test and the step:
for (let n = 3; n > 0; n = n - 1) {
  console.log(`${n}`); // 3 2 1
}
```

## Choosing counted `for` vs the other loops

| Situation | Loop |
| --- | --- |
| Known count, need the index | counted `for` |
| Unknown count, condition-driven ("until ready") | `while` ([next lesson](/language/07-control-flow/loops/02-while-and-do-while-loops)) |
| Visit every item of a collection | `for...of` ([lesson](/language/07-control-flow/loops/03-for-of-and-for-await-loops)) — usually clearer than manual indexing |

> **Common pitfall:** counting indexes manually over an array when `for...of` expresses the same iteration directly. Use the counted form when the *index itself* is data (positions, pairs of neighbouring items); use `for...of` when only the values are required.

## Common pitfalls

1. **Forgetting the update** → the condition never changes → infinite loop. Make the progress step visible.
2. **Off-by-one in the test**: `i <= items.length` reads one past the end (a catchable array Error); `i < items.length` is the safe idiom.
3. **Numeric condition** (`for (let i = 0; i; …)`) → `CP3809`. Write the comparison.
4. **Using the counter after the loop** → it is scoped to the loop. Declare it outside if you need the final value.

## Compiler optimisation of counted loops

A counted loop whose body is exactly "`push` the counter, then increment" into an array may be recognised and optimised by the compiler — an invisible speed detail, not a semantic one. Write the readable loop; let the compiler keep up.

## Recap

- Order: initializer once, then repeat { test → body → update }.
- The test must be `bool`; `i < length` is the canonical form.
- `let` counters are loop-scoped, with a fresh binding per iteration for closures.

Next lesson: [while and do...while Loops](/language/07-control-flow/loops/02-while-and-do-while-loops) — loops driven by a condition rather than a count.
