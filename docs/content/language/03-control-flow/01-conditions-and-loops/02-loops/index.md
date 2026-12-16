---
title: "Repeating work: loops"
---
## What this lesson covers

Repeating a block of work is how programs handle rows of data, retries, and "keep going until this is false". This chapter covers every loop CP3 offers, in the order you will reach for them, plus how to leave early or skip a pass.

## The words in plain language

- An **iteration** is one pass through a loop body.
- The **counter** in a counted `for` is the shared variable in its three parts: setup once, test before every pass, update after each pass.
- An **iterable** is a value whose items can be visited in order -- for `for...of` in CP3, exactly arrays and strings.
- To **enumerate** is to visit keys instead of values: indexes of an array, or keys of a `Map`.
- A **label** (`outer:`) is a signpost that lets `break` or `continue` aim at an outer loop from inside nested ones.

```ts
import console from "std/console";

const scores = [8, 10, 9];
let total = 0;
for (const score of scores) {
  total = total + score;
}
console.log(`${total}`);
```

Expected output:

```text
27
```

## The map of this chapter

- [Counted `for`](./01-for.md) -- repeat a planned number of times with a counter you control.
- [`while` and `do...while`](./02-while-and-do-while.md) -- repeat while a condition holds; `while` tests first, `do...while` runs once first.
- [`for...of` and `for await`](./03-for-of-and-for-await.md) -- visit every item of an array or string (or each awaited result), with no index to manage.
- [`for...in` over collections](./04-for-in.md) -- visit keys and indexes; plain objects and class instances are rejected, so use a `Map` for dynamic keys.
- [Break, `continue`, and labels](./05-break-continue-and-labels.md) -- leaving a loop at once, skipping to the next pass, and aiming those jumps with labels.

## Recap

- Counted `for` when the trip count is known; `while` when it is not; `for...of` for items; `for...in` for keys.
- Every loop condition must be a `bool`, and each pass must make progress toward stopping.
- `break` leaves now, `continue` starts the next pass, and a label can target an outer loop.

Next lesson: [Counted `for`](./01-for.md).
