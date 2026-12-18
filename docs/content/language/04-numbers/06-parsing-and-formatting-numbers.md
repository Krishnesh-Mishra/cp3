---
title: Parsing and Formatting Numbers
---
## What this lesson covers

Four ambient tools for turning numbers between text and values, and for testing floating-point values: **`parseTo<T>`** (checked parsing and conversion), the **`f64` formatting methods** (`toFixed`, `toPrecision`, `toExponential`, `toString(radix)`, `toLocaleString`), and the floating-point checkers **`isNaN`** and **`isFinite`** beside the predefined `NaN` and `Infinity` constants. No import is needed for any of them. Converting a value *to* text with `String(value)` is taught with strings in [Concatenating and Converting Strings](/language/05-values-and-objects/strings/07-concatenating-and-converting-strings).

## The words in plain language

- **`parseTo<T>(value)`** converts a value to the kind named between the angle brackets, and checks that nothing is lost or left over. From text, it parses the *full* string: every character must belong to the number.
- **Fixed-point notation** writes a number with a set count of digits after the decimal point: `12.5` as `"12.50"`.
- **Significant digits** are the digits that carry the value's precision, counted from the first non-zero digit: `toPrecision` formats to a requested count of them.
- **Exponential notation** writes the value as digits times a power of ten, such as `"1.2e+6"`.
- A **radix** is the base a number is written in: base 10 is decimal, base 16 is hexadecimal, base 2 is binary.
- **Thousands grouping** separates digit groups in a long decimal: `1234567` written as `"1,234,567"`.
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

`parseTo<T>` also converts between native scalars, and from a native scalar to text. There are no implicit conversions between numeric kinds, so the conversion is always written out; the full rules live in [Numeric Rules](/language/04-numbers/03-numeric-rules) and [Native Fixed-Width Types](/language/04-numbers/02-native-fixed-width-types).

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

## Formatting an `f64` as text

The `f64` formatting methods, with their exact signatures, each return a string:

| Member | Signature | What it does |
| --- | --- | --- |
| `toFixed` | `toFixed(digits?: f64)` | Returns a string in fixed-point notation |
| `toPrecision` | `toPrecision(precision?: f64)` | Returns a string with the requested significant digits |
| `toExponential` | `toExponential(digits?: f64)` | Returns a string in exponential notation |
| `toString` | `toString(radix?: f64)` | Formats the value in the requested radix |
| `toLocaleString` | `toLocaleString()` | Formats a decimal string with thousands grouping (optional locale/options arguments are accepted and ignored) |

```ts
import console from "std/console";

const price: f64 = 12.5;
const ratio: f64 = 3.14159;
const big: f64 = 1234567;
const code: f64 = 255;

console.log(price.toFixed(2));
console.log(ratio.toPrecision(3));
console.log(big.toExponential(1));
console.log(code.toString(16));
console.log(code.toString(2));
console.log(big.toLocaleString());
```

Expected output:

```text
12.50
3.14
1.2e+6
ff
11111111
1,234,567
```

- `price.toFixed(2)` writes `12.5` in fixed-point notation with two digits after the point: `"12.50"`. The argument is the digit count, not the value.
- `ratio.toPrecision(3)` writes `3.14159` with three significant digits: `"3.14"`.
- `big.toExponential(1)` writes `1234567` in exponential notation with one digit after the point: `"1.2e+6"`.
- `code.toString(16)` writes `255` in radix 16 (hexadecimal): `"ff"`. `code.toString(2)` writes it in radix 2 (binary): `"11111111"`.
- `big.toLocaleString()` formats the decimal with thousands grouping: `"1,234,567"`.
- Each call returns text, so the result can be stored in a `string` or printed directly, as here. Formatting is a presentation step: it happens at the point of printing, and does not change the `f64` value held in the variable.

## Recap

- `parseTo<T>` parses the full string and checks the range: invalid text throws `SyntaxError`, out-of-range or inexact conversions throw `RangeError` naming the value and target.
- A runtime string parsed outside a `try` block earns `CP3521`; wrap it in `try`/`catch` and read `e.name`. A failing string literal is instead reported at compile time.
- `parseTo<T>` also converts between native scalars and formats a native scalar as a `string`; CP3 has no implicit numeric conversions.
- `isNaN` and `isFinite` test `f64` values directly against the predefined `NaN` and `Infinity` constants; `Number`, `parseInt`, and `parseFloat` do not exist as builtins.
- On an `f64`: `toFixed(digits?)` for fixed-point notation, `toPrecision(precision?)` for a requested count of significant digits, `toExponential(digits?)` for exponential notation, `toString(radix?)` for a chosen base such as hex (16) or binary (2), and `toLocaleString()` for thousands grouping. Each returns a string and leaves the value unchanged.
