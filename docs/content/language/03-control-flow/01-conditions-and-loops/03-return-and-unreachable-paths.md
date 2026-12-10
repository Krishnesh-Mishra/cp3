---
title: "Return and unreachable paths"
---
## What this lesson covers

`return` ends a function and hands back its answer. This short lesson covers the two rules the compiler enforces around it: a function that promises a non-`undefined` result must provide one on **every** path, and code after a `return` in the same block is **unreachable** and is reported by the checker, since no execution can reach it.

## The words in plain language

- A **return type** is the kind of value a function promises to hand back, written after the parameter list: `function f(): number`.
- A **path** is one route from the function's first line to its end, following the branches taken.
- A path is **unreachable** when no execution can arrive there — typically statements written after a `return` in the same block.

## `return` basics

```ts
import console from "std/console";

function isBig(n: number): boolean {
  if (n > 100) {
    return true;
  }
  return false;
}

console.log(`${isBig(150)} ${isBig(3)}`); // true false
```

`return` takes effect immediately: statements after it in the block do not run. In a function declared to return `undefined`, a bare `return;` (or falling off the end) is fine.

## Every path must answer (`CP3504`)

If the declared return type is not `undefined`, the analyzer requires a value on **every** path. Falling off the end without one is `CP3504` (missing return). The checker understands common proofs of termination:

- an `if` whose both arms return;
- a `switch` **with `default`** whose clauses all terminate (see [Switch](./01-conditions/02-switch.md));
- an infinite loop (`for (;;)`) — it never falls through;
- a final `return` after any conditional structure (the `isBig` example above).

```ts
import console from "std/console";

function sign(n: number): string {
  if (n > 0) {
    return "pos";
  } else if (n < 0) {
    return "neg";
  }
  return "zero"; // every remaining path answers here
}

console.log(`${sign(-2)} ${sign(0)}`); // neg zero

// function broken(n: number): string {
//   if (n > 0) { return "pos"; }
// } // CP3504 — the n <= 0 path reaches the end with no value
```

`return` outside any function is `CP3501`.

## Unreachable code

```ts
function f(): number {
  return 1;
  // never reached: the checker knows this code cannot run
}
```

Statements after a terminating statement (`return`, `throw`, `break`, `continue`) in the same block are dead. CP3's flow analysis tracks this precisely (including constant-false branches) and reports it as `CP3505` rather than silently carrying the lines — delete them, or restructure so the code is reachable.

## `return` inside `finally` — CP3 differs from JavaScript

A `return` inside a `finally` block does **not** override the pending completion in CP3: the `finally` runs, its return value is discarded, and the original `try`/`catch` completion (return, throw, or normal) proceeds. The compiler warns (`CP3510`). Full treatment in [Errors](/language/06-modules-and-errors/02-errors).

## One combined example

```ts
import console from "std/console";

function firstBig(values: number[]): number {
  for (const v of values) {
    if (v > 100) {
      return v; // early exit from inside the loop
    }
  }
  return -1; // the not-found path — every path now answers
}

console.log(`${firstBig([3, 150, 9])}`); // 150
console.log(`${firstBig([3, 9])}`); // -1
```

## Common pitfalls

1. **Missing return on one path** (`CP3504`) — add the final `return`, or make every arm terminate.
2. **`return` inside a loop inside a function that must return a value** — returning from the loop is fine, but remember the not-found path after the loop still needs its own `return`.
3. **Dead statements after `return`** — unreachable; remove or restructure.
4. **Expecting `return` in `finally` to win** — in CP3 it is discarded (`CP3510` warns).

## Recap

- `return` exits the function with a value; bare `return;` suits `undefined` functions.
- Non-`undefined` functions must answer on every path (`CP3504`); `if`/`else` arms, a `default`-bearing exhaustive `switch`, infinite loops, and a final `return` are the recognised proofs.
- `return` outside a function is `CP3501`; unreachable code is analysed and flagged.

Next chapter: [Values and objects](/language/04-values-and-objects/01-arrays-and-objects) — how arrays, objects, and classes hold data, and what aliasing really means.
