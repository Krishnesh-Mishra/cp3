---
title: Numbers, text, and conversions
---
## What this lesson covers

The conversion names, all ambient (no imports): converting values to text, numbers, and booleans (`String`, `Number`, `Boolean`); numeric questions (`Number.isInteger`, `isNaN`, `isFinite`); loose text parsing (`parseInt`/`parseFloat`, typescript mode) and strict parsing (`parseTo`, both modes); building lists by length (`Array`); and the `atob`/`btoa` text codecs. Consult this page when a type mismatch reports that conversion is not permitted.

## The words in plain language

- A **conversion** reinterpret-casts one kind into another: text `"42"` into the number `42`. Conversions vary in honesty: some are *checked* (refuse impossible requests loudly), some are *loose* (best effort, `NaN` on failure). CP3 has both, named accordingly below.
- **`NaN`** ("not a number") is the numeric value produced by failed loose parses and impossible arithmetic. It is a `number` kind value; `NaN === NaN` is `false`, which is why `Number.isNaN` and `Object.is` exist.
- **`Infinity` / `-Infinity`** are the two endless numeric values, named as constants like `NaN`.

## `String(...)`, `Number(...)`, `Boolean(...)`: the three coercions

These three globals convert (JavaScript-style) and always produce their namesake kind. All rows below are pinned by tests:

```ts
import console from "std/console";

console.log(String(5));
console.log(`${String()}`);
console.log(`${Number("42")} ${Number("  3.5  ")} ${Number("")} ${Number("abc")}`);
console.log(`${Number(true)} ${Number(false)} ${Number(null)} ${Number(undefined)}`);
console.log(`${Boolean(0)} ${Boolean(1)} ${Boolean("")} ${Boolean("x")}`);
```

Expected output:

```text
5
undefined
42 3.5 0 NaN
1 0 0 NaN
false true false true
```

Read the rules off the output:

- `String()` with no argument converts `undefined` (prints `undefined`); extra arguments are ignored (`String(42, 1)` is `"42"`). `String(value)` is the standard way to spell a value as text — the same conversion template holes perform.
- `Number(text)` trims surrounding whitespace, parses decimal text, maps `""` to `0`, bad text to `NaN`, `true`/`false` to `1`/`0`, `null` to `0`, and `undefined` to `NaN`. It is a *coercion*, not a validation: bad input becomes `NaN`, not an error.
- `Boolean(v)` is the truthiness table as a function: `0`, `""`, `NaN`, `null`, `undefined` are `false`; everything else tested (`1`, `"x"`) is `true`.

Use the coercions when "best effort, JavaScript-style" is the intended semantics (display formatting, legacy data). For validated conversion, use `parseTo` below — the checker and runtime refuse unrepresentable inputs instead of producing `NaN`/wrapping.

## The `Number` namespace: questions and constants

`Number` is also an ambient namespace (no import). Its statics — all pinned by tests — fall into three groups:

| Member | Kind | Meaning |
| --- | --- | --- |
| `Number.isInteger(v)` | `(value: number) => boolean` | Finite with no fraction (`3` true, `3.5` false, `NaN` false) |
| `Number.isSafeInteger(v)` | `(value: number) => boolean` | Integer inside ±9007199254740991 (`9007199254740991` true, `…992` false, `1.5` false) |
| `Number.isFinite(v)` / `Number.isNaN(v)` | `(value: number) => boolean` | Strict tests on an already-numeric value (no coercion) |
| `Number.parseInt(text)` / `Number.parseFloat(text)` | `(text: string) => number` | The loose parsers, reachable via the namespace too (`"42abc"` → `42`) |
| `Number.MAX_SAFE_INTEGER`, `MIN_SAFE_INTEGER` | `number` | ±9007199254740991, the exact-integer bounds |
| `Number.EPSILON`, `MAX_VALUE`, `MIN_VALUE` | `number` | Smallest gap at 1.0; largest finite double; smallest positive double |
| `Number.POSITIVE_INFINITY`, `NEGATIVE_INFINITY`, `NaN` | `number` | The three special values, also spelled bare as `Infinity`, `-Infinity`, `NaN` |

Instance-side, numbers carry `toString(radix?)`, `toFixed(digits?)`, `toPrecision(precision?)`, and `toExponential(digits?)` (for example `(255).toString(16)` is `"ff"` and `(10).toString(2)` is `"1010"` — both pinned). Formatting operations in depth belong to the values chapter's number surface; here, remember the namespace exists and is import-free.

The **global** `isNaN`/`isFinite` differ from `Number.isNaN`/`Number.isFinite` in one way: the globals *coerce first* (`Number(x)` semantics), so `isNaN("abc")` is `true` while the strict `Number.isNaN` is for values already known numeric. Both take exactly one argument.

## Loose parses: `parseInt` / `parseFloat` (typescript mode only)

JavaScript-semantics prefix parsers, one argument exactly (any other argument list — including a `<text>, 10` radix habit — is `CP3403`):

```ts
import console from "std/console";

console.log(`${parseInt("  7 ")}`);
console.log(`${parseInt("42px")}`);
console.log(`${parseInt("0xff")}`);
console.log(`${parseInt("abc")}`);
console.log(`${parseFloat("2.5abc")} ${parseFloat(".5")} ${parseFloat("1e3")}`);
```

Expected output:

```text
7
42
255
NaN
2.5 0.5 1000
```

Rules: leading whitespace and an optional sign are skipped; `0x`/`0X` selects hexadecimal for `parseInt`, otherwise decimal; parsing stops at the first character that is not part of a number (`"42px"` → `42`); no digits at all yields `NaN`. `parseFloat` accepts the longest decimal prefix including fraction and exponent.

These two exist **only** in `"typescript"` packages. In a `"native"` package the names are undeclared and the error points at `parseTo`. They are the deliberate precision-losing tools: `parseInt` of a 20-digit identifier rounds. Reach for them for user-typed loose input where `NaN`-on-failure is the handling strategy — and check `Number.isNaN` afterwards.

## Strict conversion: `parseTo` (both modes)

`parseTo` is the checked converter: `parseTo(value, keyword)` with the target as a type keyword (`number`/`string`/`boolean`), or `parseTo<T>(value)` with a type argument (the form that names native widths). It never loses information silently:

- A **literal** source is checked at compile time; an unrepresentable literal (for example `"9223372036854775808"` into `i64`) is `CP3401`.
- A runtime string that is not valid number text throws **`SyntaxError`**.
- An out-of-range value or an inexact conversion (fraction → integer) throws **`RangeError`** naming the value and the target.
- A **non-literal string** argument outside a `try` block draws warning `CP3521` ("can throw … at runtime") — wrap such calls in `try`/`catch` (see [Errors](/language/06-modules-and-errors/02-errors)).

```ts
import console from "std/console";

const text = "42";
let out = 0;
try {
  out = parseTo<number>(text);
} catch (e) {
  out = -1;
}
console.log(`${out}`);
console.log(parseTo("123", number));
console.log(parseTo(7, string));
```

Expected output:

```text
42
123
7
```

In native mode the type-argument form targets any native numeric kind; in typescript mode the useful targets are `number`, `string`, and `boolean`. Full semantics (literal checks, both error classes, the warning) are taught in [Numeric rules](../07-native-types/03-numeric-rules.md) — this page is their home as *globals*, that page as *numeric law*.

## `Array(...)`: the length constructor, as a global

`Array` is ambient as a value (the type spelling `Array<T>` is the same name in annotation position — see [Arrays and tuples](../01-variables-and-bindings/02-types/03-composite-types/01-arrays-and-tuples.md)). The call forms that matter here:

- `Array(0).fill(1)` — length-form construction whose element kind is supplied by `.fill(...)`; the pinned suite case has length `0`.
- A bare `Array(3)` with neither annotation nor `.fill` is rejected (`CP3401`, cannot infer the element kind): length alone carries no element evidence.
- `Array("x")` against a `string[]` annotation is rejected — the single-numeric-argument length form is the only length spelling; other single values must arrive as a list literal.

List operations themselves are the values chapter's subject.

## `atob` / `btoa`: base64 text ⇄ byte text

Exactly one `string` argument each, both returning `string`: `btoa` encodes byte text as base64; `atob` decodes base64 back, rejecting malformed input with a catchable error. A CP3 string is UTF-8 — for byte-oriented encoding beyond base64, use the [Buffer codec](/standard-library/11-buffer).

## Choosing a conversion (the honest table)

| Situation | Tool |
| --- | --- |
| Format any value as display text | `String(v)` (or a template hole) |
| JavaScript-style best-effort coercion of loose data | `Number(v)` / `Boolean(v)`, then test for `NaN` where it matters |
| User-typed loose numeric text, typescript mode, `NaN`-on-failure acceptable | `parseInt` / `parseFloat` (one argument) |
| Validated text → number, any mode; any width change; text output | `parseTo<T>(v)` / `parseTo(v, T)` inside `try`/`catch` when the source is not a literal |
| Checked numeric reinterpretation (native mode) | `v as T` (throws when unrepresentable) |
| Build a list of a stated length | `Array(n).fill(v)` for value-like element kinds |

## Recap

- `String`/`Number`/`Boolean` coerce JavaScript-style; results are never errors (bad number text is `NaN`).
- `Number.*` statics answer numeric questions strictly; bare `isNaN`/`isFinite` coerce first.
- `parseInt`/`parseFloat` are typescript-mode, one-argument, prefix parsers ending in `NaN` on failure.
- `parseTo` (both modes) is the checked converter: literal errors at compile time, `SyntaxError`/`RangeError` at run time, `CP3521` warning when unguarded.
- `Array(n)` needs a `.fill` (or an annotation); `atob`/`btoa` move base64 ⇄ byte text.

Next lesson: [Objects, promises, and errors](./02-objects-promises-and-errors.md).
