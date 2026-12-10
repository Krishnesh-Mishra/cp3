---
title: "`boolean`"
---
## What this lesson covers

`boolean` is the kind of yes/no answers: exactly two values, `true` and `false`. This lesson teaches the kind, the three logical operators (`!`, `&&`, `||`), and CP3's one famous refusal: a number used directly as a condition is a compile error.

## The words in plain language

- A **`boolean`** value answers a yes/no question. `true` means yes; `false` means no. Nothing else is a boolean — not `1`, not `"yes"`.
- A **condition** is the test inside `if (...)`, `while (...)`, or a ternary `cond ? a : b`. CP3 accepts several kinds of condition (see below), but one kind is banned outright.
- The **logical operators** combine yes/no answers:
  - `!x` — "not x": flips the answer.
  - `a && b` — "a **and** b": true only when both are true.
  - `a || b` — "a **or** b": true when at least one is true.
- **Truthiness** is JavaScript's older habit: treating values like `""` (empty text) as no and `"x"` as yes. CP3 keeps truthiness for `!`, `&&`, and `||` operands — but not for bare numeric conditions.

## The core pattern

```ts
import console from "std/console";

let connected: boolean = false;
let ready = connected === false;

console.log(`${connected} ${ready}`);
console.log(`${!connected && ready}`);
console.log(`${connected || ready}`);
```

Expected output:

```text
false true
true
true
```

Comparisons (`===`, `>`, …) are how booleans are usually born: `connected === false` asks a question and the answer (`true`) is itself a `boolean`. The full comparison and operator story lives in [Conditions and loops](/language/03-control-flow/01-conditions-and-loops).

## The rule CP3 is proud of: no numeric conditions

This is a compile error in **both** package modes (`CP3809`):

```ts
let count = 3;
// if (count) { ... } // error: a numeric condition is banned JavaScript syntax
```

Write the comparison out in full:

```ts
if (count > 0) { /* ... */ }
```

The reason is precision: `if (count)` silently means "count is nonzero" in JavaScript, and that habit hides bugs (an accidental number where a flag belonged). CP3 requires the comparison to be spelled out.

Two honest exceptions, both deliberate:

1. **Nullish guards.** `if (box)` where `box` may be `undefined` or `null` is allowed — it is the standard way to prove "there is a value here" before using it. That proof is **narrowing**, taught in [Type narrowing](../02-inference-and-unions/03-type-narrowing.md).
2. **Truthiness inside `!`, `&&`, `||`.** `if ("") { ... } else { ... }` runs the else branch (empty text is falsy), and `x !== null && x.value > 0` short-circuits exactly as JavaScript programmers expect. Only a *bare numeric* condition (including a numeric union member with no nullish part) is banned; `void` conditions are the separate error `CP3415`.

## Related lessons

- Conditions, branches, loops, and short-circuit evaluation in full: [Conditions and loops](/language/03-control-flow/01-conditions-and-loops).
- Converting arbitrary values to boolean (`Boolean(0)`, `Boolean("x")`, …): [Numbers, text, and conversions](../../../99-global-builtins/01-numbers-text-and-conversions.md).
- In a `"native"` package the same kind is spelled `bool`; it is the same type internally. See [Native types](../../../07-native-types/00-overview.md).

## Common pitfalls

- **Writing `if (count)` out of JavaScript habit.** It is `CP3809`. Write `if (count > 0)` (or the intended comparison).
- **Assigning `1`/`0` to a `boolean` binding.** Kinds are enforced: `let connected: boolean = 1;` is a type mismatch. Use `true`/`false` or a comparison.
- **Confusing `&&` with bitwise `&`.** Both exist; `&&` works on answers and `&` works on integer bits (native chapter territory).

## Recap

- `boolean` holds exactly `true` or `false`; comparisons produce booleans.
- Bare numeric conditions are banned (`CP3809`) in both modes — write the comparison.
- Nullish guards (`if (box)`) and truthiness inside `!`/`&&`/`||` remain legal and useful.

Next lesson: [`undefined` and `null`](./04-undefined-and-null.md).
