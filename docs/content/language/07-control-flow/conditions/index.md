---
title: Conditions
---
## What this chapter covers

A program that only runs top-to-bottom can do very little. **Conditions** are how a program *chooses*: run this block or that one. This chapter teaches the two choosing tools CP3 has — `if`/`else` and `switch` — plus the condition rules every one of them obeys. Repeating work lives in [Loops](/language/07-control-flow/loops); combining simple questions with `&&`/`||`/`!`/`??` lives in [Logical Operators](/language/06-operators/03-logical-operators).

## The words in plain language

- A **condition** is the question inside `if (...)` or `switch (...)`: an expression whose answer selects a path.
- A **branch** (or arm) is one of the paths a condition selects: the block that runs when the answer is yes, or the `else` block when it is no.
- **Narrowing** means: after a check, the compiler knows *more* about a value's kind than it did before. After `if (box === undefined) { return … }`, the compiler knows `box` is *not* `undefined` on the following lines — so `box.a` becomes legal. Narrowing is proof-carrying: the compiler only narrows where a supported guard actually proves something. The full guard list lives in [Type Narrowing](/language/09-advanced-types/02-type-narrowing).
- In a `switch`, the **discriminant** is the value being switched on, such as `switch (mode)`.

```ts
import console from "std/console";

function grade(score: f64): string {
  if (score >= 90) {
    return "A";
  } else if (score >= 75) {
    return "B";
  } else if (score >= 60) {
    return "C";
  }
  return "retry";
}

console.log(grade(88));
```

Expected output:

```text
B
```

## The one rule every condition obeys

A **number** may not be used directly as a condition — `if (3)`, `if (count)` where `count` is a number, is a **compile error** (`CP3809`). Write the comparison out: `if (count > 0)`. The same rule applies to `while`, `do...while`, `for` tests, and the ternary condition; a `void` result there is likewise refused (`CP3415`).

Everything else passes by truthiness, JavaScript-style: `bool` conditions, nullable guards such as `if (box)` or `if (box !== undefined)`, and even string, array, and object conditions are accepted and judged by whether a value is present. The narrow exceptions and the full truthiness table are taught in [Booleans](/language/03-data-types/01-booleans) and [Logical Operators](/language/06-operators/03-logical-operators) — note the split: condition *positions* ban numbers, while `!`/`&&`/`||` *operands* keep the older truthiness rules.

## The map of this chapter

- [if, else if, and else](/language/07-control-flow/conditions/01-if-else-if-and-else) — choosing between paths, `else if` chains, guard clauses, and how guards narrow union values.
- [The switch Statement](/language/07-control-flow/conditions/02-the-switch-statement) — choosing among many labelled cases: fall-through, stacked cases, `default`, and per-case scope.

## Recap

- Conditions select branches: `if` for forks, `switch` for labelled tables.
- Numbers are banned as bare conditions (`CP3809`); write comparisons. Other kinds pass by truthiness.
- A guard can narrow a union so the following lines may use the value safely.

Next lesson: [if, else if, and else](/language/07-control-flow/conditions/01-if-else-if-and-else).
