---
title: Loops
---
## What this chapter covers

Repeating a block of work is how programs handle rows of data, retries, and "keep going until this is false". This chapter covers every loop CP3 offers, in the order you will reach for them, plus how to leave early or skip a pass.

## The words in plain language

- An **iteration** is one pass through a loop body.
- The **counter** in a counted `for` is the shared variable in its three parts: setup once, test before every pass, update after each pass.
- An **iterable** is a value whose items can be visited in order — for `for...of` in CP3, exactly arrays and strings (strings yield one `string` per code point).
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

- [The for Loop](/language/07-control-flow/loops/01-the-for-loop) — repeat a planned number of times with a counter you control: setup, test, update.
- [while and do...while Loops](/language/07-control-flow/loops/02-while-and-do-while-loops) — repeat while a condition holds; `while` tests first, `do...while` runs once first.
- [for...of and for await Loops](/language/07-control-flow/loops/03-for-of-and-for-await-loops) — visit every item of an array or string (or each awaited result), with no index to manage.
- [The for...in Loop](/language/07-control-flow/loops/04-the-for-in-loop) — visit keys and indexes; plain objects and class instances are rejected, so use a `Map` for dynamic keys.
- [Break, Continue, and Labels](/language/07-control-flow/loops/05-break-continue-and-labels) — leaving a loop at once, skipping to the next pass, and aiming those jumps with labels.

## One rule every loop obeys

Loop tests are conditions, so the condition rule applies: a bare number is refused (`CP3809`) — write `i < n`, not `i`. The full rule is in [Conditions](/language/07-control-flow/conditions). And every pass must make progress toward stopping: a loop whose body changes nothing the test depends on runs forever.

## Recap

- Counted `for` when the trip count is known; `while` when it is not; `for...of` for items; `for...in` for keys.
- `break` leaves now, `continue` starts the next pass, and a label can target an outer loop.

Next lesson: [The for Loop](/language/07-control-flow/loops/01-the-for-loop).
