---
title: Native Fixed-Width Types
---

CP3 uses the same native scalar types in standalone files, projects, and packages. Numeric behavior does not depend on a project setting. Use `i32`, `u64`, `f64`, and the other fixed-width types directly. Boolean values use `bool`.

## Literal inference

An unconstrained integer literal starts at `i32` and widens to the smallest supported integer type that can hold its exact value. A fractional literal defaults to `f64`. Context can choose a different type.

```ts
const count = 12;                  // i32
const ratio = 0.5;                 // f64
const port: u16 = 8080;            // context selects u16
const ids: u64[] = [9007199254740993];
const size = ids.length;           // usize
```

Integer literals are checked from their source digits, so values above 2^53 remain exact. Integer arithmetic is checked for overflow. Integer division truncates toward zero. Annotate a value as `f64` when it should use floating-point arithmetic.

## Conversion and parsing

Use `f128` for IEEE binary128 values when the target toolchain supports that format. Fractions written in an `f128` context or parsed from text keep binary128 precision. On GNU x86 targets, the toolchain requires libquadmath for decimal conversion. Calls to a native SDK convert to its declared C floating-point type.

```ts
const precise = parseTo<f128>("9007199254740993.0000000000000001");
const fraction: f128 = 1.25;
```

`parseTo<T>(value)` parses all of a string and checks the target range. It also performs checked conversions between numeric types and can format a value as a string. Invalid text throws `SyntaxError`, while out-of-range or inexact integer conversions throw `RangeError`. Handle these errors when input is not already validated.

```ts
const whole: i64 = parseTo<i64>(input);
const measurement: f64 = parseTo<f64>(input);
const text: string = parseTo<string>(whole);
```

For explicit numeric conversions, `value as T` checks that the result is representable. Mixed numeric types do not silently convert.

## Standard-library widths

APIs retain their native return types. Collection lengths and sizes use `usize`, signed search results use `isize`, ports use `u16`, file sizes and 64-bit checksums use `u64`, and epoch timestamps use `i64`. Package boundaries preserve these declared widths, including exact integers above 2^53.

See [Numeric rules](/language/04-numbers/03-numeric-rules) for inference, arithmetic, indexing, and conversions.
