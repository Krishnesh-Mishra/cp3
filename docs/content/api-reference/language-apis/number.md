---
title: Number
---
The `number` type is a 64-bit floating-point value. It supports decimal, fractional, exponent (`1e3`), hexadecimal (`0xFF`), binary and octal literals, with optional `_` separators such as `1_000_000`.

A `number` represents whole numbers exactly only in the range -(2^53 - 1) to 2^53 - 1 (about nine quadrillion). Larger integers require the native fixed-width types (`i32`, `u64`, and so on); see the [number type guide](/language/01-variables-and-bindings/02-types/01-primitive-types/01-number.md). No import is required for anything on this page; this page is a lookup table following the [types guide](/language/01-variables-and-bindings/02-types/).

## Parsing and conversion

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `parseTo` | `parseTo(value, number): number` · `parseTo(value, string): string` · `parseTo(value, boolean): boolean` | A value, and the kind of thing to turn it into | The chosen kind | The careful converter. Text that is not valid, or a value that does not fit, stops the program with an error instead of silently rounding — never a quiet wrong answer. Works in both project modes. |
| `parseTo<T>` | `parseTo<T>(value): T` | A value, with the target kind written in angle brackets | `T` | Same converter, other spelling: `parseTo<u16>("8080")` turns the text `"8080"` into the exact small integer type `u16`. |
| `parseInt` | `parseInt(text: string): number` | Text to read | `number` | The loose, old-style reader: reads whole-number digits from the start of the text and stops at the first non-digit. **TypeScript-mode projects only** (see [global functions](./global-functions.md)). |
| `parseFloat` | `parseFloat(text: string): number` | Text to read | `number` | The loose reader for decimals: reads `12.5` from `"12.5kg"`. **TypeScript-mode projects only.** |

The conversion rules are as follows (details in [native numeric rules](/language/07-native-types/03-numeric-rules)):

- `parseTo` can only convert single values (text, numbers, true/false) — not lists or objects.
- When the text is written directly in source code (a *literal*, like `"8080"`), the compiler checks it immediately and reports an error if it cannot fit.
- When the text arrives at run time (typed by a user, read from a file), a bad value throws — catch it with `try`/`catch`. Reading a run-time string with `parseTo` outside a `try` block earns a warning (`CP3521`).
- In a `"native"` project there are **no** automatic number conversions at all: an `i32` will not quietly become an `i64`. Use `parseTo<T>(x)` whenever the kind changes.

```ts
const port = parseTo<u16>("8080");   // checked while compiling
const n = parseTo("123", number);    // the other spelling
const text = parseTo(port, string);  // and back to text
```

## `Number.` helpers and constants

`Number.` provides static checkers and constants on the number type.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Number.isInteger` | `Number.isInteger(value: number): boolean` | A number | `boolean` | Yes if it is a whole number with no fractional part (and not infinite). |
| `Number.isSafeInteger` | `Number.isSafeInteger(value: number): boolean` | A number | `boolean` | Yes if it is a whole number in the range a `number` counts exactly, −(2^53 − 1) to 2^53 − 1. |
| `Number.isFinite` | `Number.isFinite(value: number): boolean` | A number | `boolean` | Yes if it is an ordinary finite number — not `NaN` and not an infinity. |
| `Number.isNaN` | `Number.isNaN(value: number): boolean` | A number | `boolean` | Yes if it is `NaN` ("not a number", the result of failed loose parsing). |
| `Number.parseInt` | `Number.parseInt(text: string): number` | Text to read | `number` | Same loose reader as the global `parseInt`. It always returns a CP3 `number`, regardless of the project type mode — prefer `parseTo<T>` when an exact native width is needed. |
| `Number.parseFloat` | `Number.parseFloat(text: string): number` | Text to read | `number` | Same loose reader as the global `parseFloat`, with the same always-`number` rule. |
| `Number.MAX_SAFE_INTEGER` | `Number.MAX_SAFE_INTEGER: number` | — | `number` | 9007199254740991 — the largest whole number a `number` counts exactly. |
| `Number.MIN_SAFE_INTEGER` | `Number.MIN_SAFE_INTEGER: number` | — | `number` | The negative of that: −9007199254740991. |
| `Number.EPSILON` | `Number.EPSILON: number` | — | `number` | The tiniest step `number` can make near 1. |
| `Number.MAX_VALUE` | `Number.MAX_VALUE: number` | — | `number` | The largest finite `number` there is. |
| `Number.MIN_VALUE` | `Number.MIN_VALUE: number` | — | `number` | The smallest positive `number` (closer to zero than anything else). |
| `Number.POSITIVE_INFINITY` | `Number.POSITIVE_INFINITY: number` | — | `number` | Positive infinity. |
| `Number.NEGATIVE_INFINITY` | `Number.NEGATIVE_INFINITY: number` | — | `number` | Negative infinity. |
| `Number.NaN` | `Number.NaN: number` | — | `number` | The "not a number" value. |

## Writing a number as text

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `toFixed` | `toFixed(digits?: number): string` | How many decimal places (default 0) | `string` | Writes the number with exactly that many digits after the point: `(2).toFixed(2)` gives `"2.00"`. |
| `toPrecision` | `toPrecision(precision?: number): string` | How many significant digits in total | `string` | Writes the number using that many meaningful digits, switching to scientific notation when that fits better. |
| `toExponential` | `toExponential(digits?: number): string` | Digits after the point | `string` | Writes the number in scientific form, like `"1.23e3"`. |
| `toString` | `toString(radix?: number): string` | Optional base (default 10) | `string` | Writes the number as text. With base 16 the result is hexadecimal text. |
| `toLocaleString` | `toLocaleString(locale?: string, options?: unknown): string` | Optional locale name and options | `string` | Writes the decimal spelling with thousands grouping in the integer part. CP3 carries no locale data, so the locale/options arguments are accepted and ignored. |

`Number(x)` is the converting function: `Number(value): number` turns most values into a number the loose way. See [global functions](./global-functions.md).

## Global testing functions

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `isNaN` | `isNaN(value): boolean` | Anything | `boolean` | Converts the value to a number first, then asks if it came out as `NaN`. |
| `isFinite` | `isFinite(value): boolean` | Anything | `boolean` | Converts first, then asks if the result is an ordinary finite number. |

These looser globals convert their argument first; the strict `Number.isNaN` / `Number.isFinite` above never convert — they only accept a `number` in the first place.

## Numerical notes

- `7 / 2` is `3.5`: dividing two `number`s gives a decimal answer. (Native whole-number types divide differently — the answer is rounded down toward zero, and dividing by zero stops the program.)
- `0` counts as "false" when tested, and `NaN` is not equal to anything, not even itself.
- Adding text and a number — `"total: " + 5` — is a compile error (`CP3411`). Put the value inside a template literal instead: `` `total: ${n}` ``.

## Related pages

- [Global functions](./global-functions.md) — `parseInt`, `parseTo`, `isNaN`, `isFinite`
- [Native numeric rules](/language/07-native-types/03-numeric-rules) — exact integer types and conversions
- [Project type modes](/language/07-native-types/01-project-type-system) — `"typescript"` vs `"native"` projects
