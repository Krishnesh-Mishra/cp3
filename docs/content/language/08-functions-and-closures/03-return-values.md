---
title: Return Values and Early Returns
---
## What this lesson covers

`return` ends a function and hands back its answer. This short lesson covers the two rules the compiler enforces around it: a function that promises a non-`undefined` result must provide one on **every** path, and code after a `return` in the same block is **unreachable**: no execution can reach it, and the checker does not diagnose it — it compiles silently, so delete it yourself.

## The words in plain language

- A **return type** is the kind of value a function promises to hand back, written after the parameter list: `function f(): f64`.
- A **path** is one route from the function's first line to its end, following the branches taken.
- A path is **unreachable** when no execution can arrive there — typically statements written after a `return` in the same block.

## `return` basics

```ts
import console from "std/console";

function isBig(n: f64): bool {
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
- a `switch` **with `default`** whose non-empty clauses all end in `return` or `throw` (see [Switch](/language/07-control-flow/conditions/02-the-switch-statement));
- a `try` whose `try` or `catch` arm terminates;
- a block whose last statement is itself terminating (one of the above, or a final `return`/`throw`);
- a final `return` after any conditional structure (the `isBig` example above).

```ts
import console from "std/console";

function sign(n: f64): string {
  if (n > 0) {
    return "pos";
  } else if (n < 0) {
    return "neg";
  }
  return "zero"; // every remaining path answers here
}

console.log(`${sign(-2)} ${sign(0)}`); // neg zero

// function broken(n: f64): string {
//   if (n > 0) { return "pos"; }
// } // CP3504 — the n <= 0 path reaches the end with no value
```

`return` outside any function is `CP3501`.

## Unreachable code

```ts
function f(): f64 {
  return 1;
  // never reached — and CP3 does not diagnose it; delete dead lines yourself
}
```

Statements after a terminating statement (`return`, `throw`, `break`, `continue`) in the same block are dead — they never run. CP3 does not currently diagnose them: the `CP3505` code exists in the diagnostic table but is never emitted, and constant-false branches are not tracked either. Dead lines compile silently, so read for them and delete them, or restructure so the code is reachable.

## `return` inside `finally` — CP3 differs from JavaScript

A `return` inside a `finally` block does **not** override the pending completion in CP3: the `finally` runs, its return value is discarded, and the original `try`/`catch` completion (return, throw, or normal) proceeds. The compiler warns (`CP3510`). Full treatment in [Errors](/language/11-error-handling/01-throwing-and-catching-errors).

## One combined example

```ts
import console from "std/console";

function firstBig(values: f64[]): f64 {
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
- Non-`undefined` functions must answer on every path (`CP3504`); `if`/`else` arms that both return, a `try` with a terminating arm, a `default`-bearing `switch` whose clauses end in `return`/`throw`, a block ending in a terminating statement, and a final `return` are the recognised proofs. Infinite loops and `break`-terminated switches do **not** count.
- `return` outside a function is `CP3501`; unreachable code is not diagnosed — it compiles silently.

Next chapter: [Values and objects](/language/05-values-and-objects/objects/01-object-literals) — how arrays, objects, and classes hold data, and what aliasing really means.
