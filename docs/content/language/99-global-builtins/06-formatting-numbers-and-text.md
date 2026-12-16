---
title: Formatting numbers and text
---
## What this lesson covers

Turning an `f64` into the exact text you want -- fixed-point, significant digits, exponential form, a chosen radix, and thousands grouping -- plus the two general converters `String(value)` and `Boolean(value)`, and the base64 pair `atob`/`btoa`. No import is needed for any of these names; printing still goes through the imported console.

## The words in plain language

- **Fixed-point notation** writes a number with a set count of digits after the decimal point: `12.5` as `"12.50"`.
- **Significant digits** are the digits that carry the value's precision, counted from the first non-zero digit: `toPrecision` formats to a requested count of them.
- **Exponential notation** writes the value as digits times a power of ten, such as `"1.2e+6"`.
- A **radix** is the base a number is written in: base 10 is decimal, base 16 is hexadecimal, base 2 is binary.
- **Thousands grouping** separates digit groups in a long decimal: `1234567` written as `"1,234,567"`.
- **Byte text** is a `string` carrying bytes; `btoa` encodes byte text as base64 and `atob` decodes base64 back into byte text.

## Formatting an `f64`

The `f64` formatting methods, with their exact signatures, each return a string:

| Member | Signature | What it does |
| --- | --- | --- |
| `toFixed` | `toFixed(digits?: f64)` | Returns a string in fixed-point notation |
| `toPrecision` | `toPrecision(precision?: f64)` | Returns a string with the requested significant digits |
| `toExponential` | `toExponential(digits?: f64)` | Returns a string in exponential notation |
| `toString` | `toString(radix?: f64)` | Formats the value in the requested radix |
| `toLocaleString` | `toLocaleString()` | Formats a decimal string with thousands grouping |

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

## `String(value)`: text as a value

`String(value): string` converts a supported value to text. A template literal already interpolates a value into a sentence while the sentence is being built; `String(value)` is for when you need the converted text itself -- stored in a `string` variable, printed on its own, or passed on as text:

```ts
import console from "std/console";

const count: f64 = 42;
const label: string = String(count);
console.log(`count=${count}`);
console.log(label);
```

Expected output:

```text
count=42
42
```

- The template literal `` `count=${count}` `` builds the sentence at print time, converting `count` as part of the interpolation.
- `String(count)` performs the same conversion ahead of time and binds the resulting text `"42"` to `label`, which is then printed on its own line.
- Use the template when the text is part of a larger message; use `String(value)` when a `string` value is what the code needs next.

## `Boolean(value)`: truthiness, recalled

`Boolean(value): bool` converts a supported value using truthiness. The full lesson is [Boolean](../01-variables-and-bindings/02-types/01-primitive-types/03-boolean.md); the recap that matters here is that truthiness answers "is there a value here?", not "what does this text spell?":

```ts
import console from "std/console";

console.log(`${Boolean("")} ${Boolean("x")} ${Boolean(0)}`);
console.log(`${Boolean("false")} ${parseTo<bool>("false")}`);
```

Expected output:

```text
false true false
true false
```

- Empty text is falsy, non-empty text is truthy, and `0` is falsy: `false true false`.
- `Boolean("false")` is `true`, because the text is non-empty -- truthiness does not read the spelling. `parseTo<bool>("false")` is `false`, because `parseTo` parses and checks the text. To read `"true"`/`"false"` text, use `parseTo<bool>`.
- A bare numeric condition such as `if (count)` remains a compile error (`CP3809`); `Boolean(value)` is the explicit conversion, and comparisons such as `count > 0` are how numeric questions are asked. See [Boolean](../01-variables-and-bindings/02-types/01-primitive-types/03-boolean.md).

## Base64: `btoa` and `atob`

`btoa(text: string): string` encodes byte text as base64 (the letters-and-numbers code used in links and pasted data), and `atob(text: string): string` decodes base64 back into byte text. The pair round-trips:

```ts
import console from "std/console";

const encoded: string = btoa("hello");
const decoded: string = atob(encoded);
console.log(`${encoded} ${decoded}`);
```

Expected output: `aGVsbG8= hello`

- `btoa("hello")` encodes the byte text `"hello"` as the base64 text `"aGVsbG8="`.
- `atob(encoded)` decodes that base64 text back to the original byte text `"hello"`.
- Malformed input to `atob` is a catchable error, so decode untrusted text inside `try`/`catch`:

```ts
import console from "std/console";

try {
  const bad: string = atob("not valid base64!!");
  console.log(`decoded:${bad}`);
} catch (e) {
  console.log("bad input rejected");
}
```

Expected output: `bad input rejected`

- The text is not valid base64, so `atob` throws instead of returning a string, and the catch branch runs.
- CP3 text is UTF-8, and `atob`/`btoa` work at the byte-text level only. For richer byte encodings, use the Buffer codecs in [Working with bytes: Buffer, Blob and File](../08-buffer/index.md).

## Recap

- On an `f64`: `toFixed(digits?: f64)` for fixed-point notation, `toPrecision(precision?: f64)` for a requested count of significant digits, `toExponential(digits?: f64)` for exponential notation, `toString(radix?: f64)` for a chosen base such as hex (16) or binary (2), and `toLocaleString()` for thousands grouping. Each returns a string and leaves the value unchanged.
- `String(value)` converts a supported value to text as a value of its own; a template literal converts while building a sentence.
- `Boolean(value)` applies truthiness -- empty text and `0` are false, non-empty text is true -- and never parses spelling; use `parseTo<bool>` to read `"true"`/`"false"` text.
- `btoa` encodes byte text as base64 and `atob` decodes it back; malformed base64 input is a catchable error. Richer byte codecs live in the Buffer chapter.

Next lesson: [Global built-ins index](./index.md).
