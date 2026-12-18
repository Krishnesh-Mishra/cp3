---
title: Arithmetic Operators
---
## What this lesson covers

`+`, `-`, `*`, `/`, `%`, and `**` — plus unary `-` and `+`. What arithmetic *does* depends on the kinds of its operands, so this page teaches the operators together with the two numeric worlds they run in: **literal/`f64` arithmetic** (fractions, `Infinity`, `NaN`) and **native integer arithmetic** (exact, checked, traps on overflow). The number chapters own the kinds; this page owns the operators.

## The words in plain language

- The **remainder** operator `%` gives what is left after division: `7 % 3` is `1`. CP3's remainder takes the **dividend's sign**: `-7 % 3` is `-1`, `7 % -3` is `1`.
- **Power** `**` raises to a power: `2 ** 10` is `1024`. It is **right-associative**: `2 ** 3 ** 2` means `2 ** (3 ** 2)` = `512`, not `(2 ** 3) ** 2`.
- Unary `-` negates and unary `+` is a no-op that keeps the value: `-x`, `+n`.

## The operators on `f64` and literals

```ts
import console from "std/console";

console.log(2 + 3);       // 5
console.log(6 * 7);       // 42
console.log(7 / 2);       // 3.5
console.log(7 % 3);       // 1
console.log(-7 % 3);      // -1
console.log(2 ** 10);     // 1024
console.log(2 ** -1);     // 0.5
console.log(2 ** 3 ** 2); // 512
console.log(0 ** 0);      // 1
```

Literal-only arithmetic is `f64`-family arithmetic, the JavaScript-flavoured kind: `1 / 0` is `Infinity`, `0 / 0` is `NaN`, `5 % 0` is `NaN`, and `0.1 + 0.2` prints `0.30000000000000004` because binary fractions are approximate. Comparisons follow: `NaN === NaN` is `false`, while `-0 === 0` is `true` (see [Comparison Operators](/language/06-operators/02-comparison-operators)).

```ts
import console from "std/console";

let x = 5;
console.log(-x);  // -5
console.log(+x);  // 5
console.log(1 / 0);    // Infinity
console.log(0 / 0);    // NaN
console.log(0.1 + 0.2); // 0.30000000000000004
```

## The trap: a variable divided is not a literal divided

Inference changes the arithmetic. A bare `7` in an expression is an `f64`-family literal, so `7 / 2` is `3.5`. But `let x = 7;` infers `x` as the integer kind `i32` — and integer division truncates:

```ts
import console from "std/console";

console.log(7 / 2); // 3.5 — literal arithmetic
let whole = 7;      // inferred i32
console.log(whole / 2); // 3 — integer division truncates toward zero
```

Write the kind you mean: annotate `let whole: f64 = 7;` for fractional division, or convert explicitly with `parseTo<f64>(whole)` / `whole as f64` (see [Numeric Rules](/language/04-numbers/03-numeric-rules)). There are **no implicit conversions** between numeric kinds, in arithmetic or anywhere else (`CP3411`) — mixing an `i32` variable with an `f64` literal in one expression is an error, not a conversion.

## Native integer arithmetic: exact and checked

On native integer kinds (`i32`, `u8`, …) the same operators are integer operations with overflow checks: a result outside the kind's range **throws** a catchable `Error` instead of wrapping — including overflow through `++`, `--`, and compound assignment. Division truncates toward zero; `%` takes the dividend's sign. Deliberate wraparound is opt-in by name: `.wrappingAdd()`, `.wrappingSub()`, `.wrappingMul()`. And `**` on a native integer is refused (`CP3406` — convert to `f64` first, since CP3 has `**` only as floating-point power). Full rules in [Numeric Rules](/language/04-numbers/03-numeric-rules) and [Native Fixed-Width Types](/language/04-numbers/02-native-fixed-width-types).

## String `+`

`+` on two strings concatenates: `"a" + "b"` is `"ab"`. Mixing kinds is a compile error — `"a" + 1` and `1 + "a"` are both refused, with no implicit conversion. Use a template literal or `String(value)` instead (see [Concatenating and Converting Strings](/language/05-values-and-objects/strings/07-concatenating-and-converting-strings)).

## Common pitfalls

- **Expecting `7 / 2` and `x / 2` to agree.** They differ by inference (above): literal arithmetic is `f64`-family, an inferred integer variable divides as an integer.
- **Expecting integer overflow to wrap.** It throws. Use a wider kind or `.wrappingAdd()` when wrapping is truly intended.
- **Using `**` on integer variables.** Convert to `f64` first (`CP3406`).
- **Writing `"a" + 1`.** Concatenation is string-to-string only.

## Recap

- `+ - * / % **` and unary `- +`; `%` takes the dividend's sign; `**` is right-associative and floating-point only.
- Literal/`f64` arithmetic gives fractions, `Infinity`, and `NaN`; native integer arithmetic is exact, truncating, and overflow-checked.
- No implicit conversions between kinds — annotate or convert (`parseTo`, `as`) explicitly.
