---
title: The switch Statement
---
## What this lesson covers

When the same value is compared against many alternatives — a mode name, an enum member, a status code — a chain of `if`s gets long and repetitive. A **`switch`** states the same choice as a labelled table: *case this → do that*. This lesson teaches the shape, the two behaviours to notice carefully (fall-through and per-case scope), and when `switch` beats `if`.

## The words in plain language

- The **discriminant** is the value being switched on: `switch (mode)` — `mode` is the discriminant.
- A **case clause** is one labelled possibility: `case "fast":`.
- The **`default` clause** catches every value that matched no case.
- To **fall through** means to keep executing into the next clause's statements when a clause ends without `break`.
- `break` exits the whole `switch` (or an enclosing loop).

## The shape

```ts
import console from "std/console";

let mode = "safe";
switch (mode) {
  case "safe":
    mode = "fast";
    break;
  case "fast":
    console.log("fast mode");
    break;
  default:
    console.log("unknown mode");
}
console.log(mode); // fast
```

How it runs, step by step:

1. The discriminant expression is evaluated **once**.
2. Each `case` expression is compared against it, top to bottom, until one matches (or none do).
3. Execution starts at the matching clause (or at `default`, or after the `switch` if there is no `default` and nothing matched).

## Fall-through: the behaviour to respect

A clause with statements but **no `break`** does not stop at its end — control flows into the *next* clause and keeps going. This is inherited JavaScript behaviour (the CP3 test corpus pins it: matching `Color.Red` in a switch prints both the `Red` and `Green` lines). Sometimes falling through is the intended grouping; in most cases it is a forgotten `break`.

```ts
import console from "std/console";

enum Color {
  Red,
  Green,
  Blue,
}

let c = Color.Red;
switch (c) {
  case Color.Red:
    console.log("r");
  case Color.Green: // reached by falling through from Red!
    console.log("g");
    break;
  case Color.Blue:
    console.log("b");
    break;
}
// r
// g
```

The deliberate version of falling through is the **empty clause**: several cases stacked with no statements between them share one body.

```ts
import console from "std/console";

function weekend(day: string): bool {
  switch (day) {
    case "Sat":
    case "Sun":
      return true; // Sat and Sun share this body by falling through empty clauses
    case "Mon":
    case "Tue":
    case "Wed":
    case "Thu":
    case "Fri":
      return false;
    default:
      return false;
  }
}

console.log(`${weekend("Sun")}`); // true
```

## Scope of each clause

Every clause runs in its **own lexical scope**: a `let` declared in one clause is not visible in another clause. This CP3 rule prevents the classic JavaScript problem of the same variable being redeclared in two cases; each clause declares what it requires.

## `switch` as the end of a function

A `switch` **with a `default`** whose non-empty clauses all end in `return` or `throw` counts as a *terminating statement* for return-path checking: a function can end with such a `switch` and satisfy the "every path returns" rule (see [Return Values and Early Returns](/language/10-functions-and-closures/03-return-values)). `break`-terminated clauses do **not** count — a `break` only leaves the switch, and execution continues after it. Without a `default`, execution may skip the switch entirely, so it cannot prove termination by itself.

## One combined example

```ts
import console from "std/console";

enum Status {
  Ready = "ready",
  Failed = "failed",
}

function message(s: Status): string {
  switch (s) {
    case Status.Ready:
      return "all good";
    case Status.Failed:
      return "needs attention";
    default:
      return "unknown state";
  }
}

console.log(message(Status.Ready)); // all good
console.log(message(Status.Failed)); // needs attention
```

## When to use `switch` and when to use `if`

| Situation | Reach for |
| --- | --- |
| One value compared against many constants (enum members, literal strings) | `switch` — the table is checkable, exhaustiveness visible |
| Compound conditions (`x > 0 && ready`) | `if` — `switch` cases are single equality tests |
| Ranges (`score >= 90`) | `if`/`else if` chain |
| No match should do nothing | either; `switch` without `default` simply skips |

## Common pitfalls

1. **Forgotten `break`** → silent fall-through into the next clause. Intentional sharing belongs in stacked *empty* clauses.
2. **Declaring a `let` in one clause and using it in another** → not in scope. Each clause has its own scope.
3. **Missing `default`** when a function must return on every path → the checker complains about a missing return; adding `default` (when every clause terminates) proves termination.

## Recap

- The discriminant is evaluated once; cases compare in order; `default` catches the rest.
- No `break` means fall-through — stack empty cases to group deliberately.
- Each clause has its own scope.
- A `switch` with `default` where every clause terminates is a terminating statement.

Next lesson: [Logical Operators: &&, ||, !, and ??](/language/07-operators/03-logical-operators) — combining questions, and why the right side sometimes never runs.
