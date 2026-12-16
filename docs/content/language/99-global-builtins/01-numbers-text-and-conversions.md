---
title: Numbers, text, and conversions
---
## What this lesson covers

Four ambient tools for turning values between kinds and testing floating-point values: **`parseTo<T>`** (checked parsing and conversion), **`String(value)`**, **`Boolean(value)`**, and the floating-point checkers **`isNaN`** and **`isFinite`** beside the predefined `NaN` and `Infinity` constants. No import is needed for any of them.

## The words in plain language

- **`parseTo<T>(value)`** converts a value to the kind named between the angle brackets, and checks that nothing is lost or left over. From text, it parses the *full* string: every character must belong to the number.
- **`String(value)`** converts a supported value to text: `String(value): string`.
- **`Boolean(value)`** converts a supported value by *truthiness*: `Boolean(value): bool`. Truthiness is the older habit where empty text counts as no and non-empty text counts as yes; it is taught in [Boolean](../01-variables-and-bindings/02-types/01-primitive-types/03-boolean.md).
- **`NaN`** and **`Infinity`** are predefined `f64` constants. `isNaN(value: f64): bool` tests for `NaN`; `isFinite(value: f64): bool` tests whether an `f64` value is finite.

## Reading numbers out of text

`parseTo<T>(value: string): T` parses the full string as the requested native scalar and checks its range. Invalid text throws `SyntaxError`; an out-of-range or inexact value throws `RangeError`.

```ts
import console from "std/console";

const port: u16 = parseTo<u16>("8080");
const price: f64 = parseTo<f64>("12.50");
console.log(`${port} ${price}`);
```

Expected output: `8080 12.5`

- `parseTo<u16>("8080")` reads the whole text `"8080"` as a `u16` and binds it to `port`.
- `parseTo<f64>("12.50")` reads the whole text `"12.50"` as an `f64`; printed back, the trailing zero is gone, so the line shows `12.5`.
- The log line prints both values in one template literal.

`parseTo<T>` also converts between native scalars, and from a native scalar to text. There are no implicit conversions between numeric kinds, so the conversion is always written out; the full rules live in [Numeric rules](../07-native-types/03-numeric-rules.md) and [Numeric types in every CP3 project](../07-native-types/01-project-type-system.md).

```ts
import console from "std/console";

const small: i8 = parseTo<i8>("127");
const wider: i64 = parseTo<i64>(small);
const text: string = parseTo<string>(wider);
console.log(`${small} ${wider} ${text}`);
```

Expected output: `127 127 127`

- `small` starts as text parsed to `i8`, then `wider` is the same value converted from `i8` to `i64` with `parseTo<i64>(small)`.
- `parseTo<string>(wider)` formats the number as text and binds it to `text`.
- Converting the other way, an inexact conversion such as a fraction to an integer, or a value outside the target range, throws `RangeError` instead of silently truncating.

## Handling parse errors with `try`/`catch`

Text that arrives at run time is not known when the program is checked, so a runtime string passed to `parseTo` outside a `try` block earns warning `CP3521` ("can throw SyntaxError/RangeError at runtime"). Wrap the call in `try`/`catch` when the text is not known at compile time:

```ts
import console from "std/console";

function trySmall(text: string): undefined {
  try {
    const value: i8 = parseTo<i8>(text);
    console.log(`ok:${value}`);
  } catch (e) {
    console.log(`bad:${e.name}`);
  }
}
trySmall("128");
trySmall("12x");
trySmall("127");
```

Expected output:

```text
bad:RangeError
bad:SyntaxError
ok:127
```

- `"128"` is valid number text, but it is out of range for `i8`, so the catch reports `RangeError` through `e.name`.
- `"12x"` is not valid number text as a whole, so it reports `SyntaxError`.
- `"127"` parses and fits, so the `try` branch logs `ok:127`.
- A string *literal* is different: a literal that fails conversion, such as `parseTo<i8>("128")` written directly, is checked at compile time and reported then, not caught at run time. The catchable path is for runtime strings, which is exactly the case `CP3521` warns about outside a `try` block.

## `String(value)` and `Boolean(value)`

`String(value)` converts a supported value to text. `Boolean(value)` applies truthiness. Neither parses spelling: `Boolean` never reads the word `"false"` as a no answer, because non-empty text is truthy. For checked parsing of the text `"true"` or `"false"`, use `parseTo<bool>(text)`:

```ts
import console from "std/console";

const port: u16 = parseTo<u16>("8080");
console.log(String(port));
console.log(`${Boolean("")} ${Boolean("x")} ${Boolean(0)}`);
console.log(`${parseTo<bool>("true")} ${parseTo<bool>("false")}`);
```

Expected output:

```text
8080
false true false
true false
```

- `String(port)` gives the text `"8080"`; printing it shows the port digits.
- `Boolean("")` is `false` (empty text is falsy), `Boolean("x")` is `true` (non-empty text is truthy), and `Boolean(0)` is `false`.
- `parseTo<bool>("true")` is `true` and `parseTo<bool>("false")` is `false`, because `parseTo` reads the spelling and checks it, while `Boolean` only applies truthiness.
- Note the boundary from the boolean lesson: a bare numeric condition such as `if (count)` is a compile error (`CP3809`). `Boolean(value)` is the explicit conversion to write when a truthiness answer is what you mean; for numeric tests, write the comparison, as in `if (count > 0)`.

## Checking `NaN`, `Infinity`, and finite values

`isNaN(value: f64): bool` identifies the floating-point `NaN` value, and `isFinite(value: f64): bool` identifies finite values. `Number`, `parseInt`, and `parseFloat` are not CP3 builtins, so these checkers -- not a conversion -- are how a floating-point value is tested:

```ts
import console from "std/console";

console.log(`${isNaN(NaN)} ${isFinite(NaN)}`);
console.log(`${isNaN(Infinity)} ${isFinite(Infinity)}`);
console.log(`${isFinite(1)}`);
```

Expected output:

```text
true false
false false
true
```

- `NaN` itself: `isNaN` answers `true` and `isFinite` answers `false`.
- `Infinity`: `isNaN` answers `false` (it is not `NaN`) and `isFinite` answers `false` (it is not finite).
- An ordinary value such as `1`: `isFinite` answers `true`.

For formatting an `f64` as text, see [Formatting numbers and text](./06-formatting-numbers-and-text.md), which also treats `atob(text)` (decodes base64 to byte text) and `btoa(text)` (encodes byte text as base64) in full.

## Recap

- `parseTo<T>` parses the full string and checks the range: invalid text throws `SyntaxError`, out-of-range or inexact conversions throw `RangeError` naming the value and target.
- A runtime string parsed outside a `try` block earns `CP3521`; wrap it in `try`/`catch` and read `e.name`. A failing string literal is instead reported at compile time.
- `parseTo<T>` also converts between native scalars and formats a native scalar as a `string`; CP3 has no implicit numeric conversions.
- `String(value)` makes text; `Boolean(value)` applies truthiness (empty text and `0` are false, non-empty text is true). To read the spelling `"true"`/`"false"`, use `parseTo<bool>`.
- `isNaN` and `isFinite` test `f64` values directly against the predefined `NaN` and `Infinity` constants; `Number`, `parseInt`, and `parseFloat` do not exist as builtins.

Next lesson: [Objects, promises, and errors](./02-objects-promises-and-errors.md).
