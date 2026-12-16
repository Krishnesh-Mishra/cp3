---
title: Making decisions
---
## What this lesson covers

A program that only runs top-to-bottom in order can do very little. This chapter covers the choosing tools: asking a yes/no question and taking one path or another, choosing among many labelled cases, and combining questions with `and`, `or`, and `not`.

## The words in plain language

- A **condition** is a `bool` question inside `if (...)` or `while (...)` -- it must answer `true` or `false`, never a bare number.
- A **branch** (or arm) is one path the condition selects: the block that runs when the answer is yes, or the `else` block when it is no.
- **Narrowing** is the compiler learning more after a check -- after an `undefined` guard, the surviving lines may use the value as present.
- The **discriminant** in a `switch` is the value switched on, such as `switch (mode)`.
- To **short-circuit** is to stop evaluating once the answer is decided, so the right side of `&&`/`||` may never run.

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

## The map of this chapter

- [`if`/`else` and narrowing](./01-if-else-and-narrowing.md) -- the fork in the road, `else if` chains, and how guards prove what a value must be.
- [`switch`](./02-switch.md) -- the same choice as a labelled table, with `break` and careful fall-through between cases.
- [Boolean operators and short-circuiting](./03-boolean-operators.md) -- `&&`, `||`, `!`, and `??`, and why the right side sometimes never runs.

## Recap

- Conditions answer yes or no; write comparisons out instead of using a number directly.
- A guard can narrow a union so the following lines may use the value safely.
- `switch` suits many labelled alternatives; `&&`/`||` short-circuit once the answer is decided.

Next lesson: [`if`/`else` and narrowing](./01-if-else-and-narrowing.md).
