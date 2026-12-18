---
title: Number Types
---

CP3 has signed and unsigned integer types with fixed widths, plus `f32` and `f64` for floating-point values. Use integers for exact counts and identifiers. Use `f64` when fractional arithmetic is intended.

```ts
const count = 42;            // i32
const ratio: f64 = 10 / 4;  // 2.5
const identifier: u64 = 9007199254740993;
```

Unconstrained integer literals widen from `i32` to the smallest integer type that can hold their exact value. A fractional or exponent spelling (`1.5`, `1e3`, `1.5e-3`) makes a literal `f64` by default — a decimal point is not the only trigger. An annotation or other type context can select another supported width.

Integer arithmetic is checked for overflow, and integer division truncates toward zero. For deliberate wraparound use `.wrappingAdd()`, `.wrappingSub()`, or `.wrappingMul()`. Numeric values do not silently convert between types. Use `parseTo<T>(value)` or a checked `value as T` conversion.

Floating-point values can represent fractions and the special values `NaN` and `Infinity`. Their precision is finite. Do not convert a large exact integer to `f64` if its low digits must be preserved.

A numeric value's runtime `typeof` is its exact kind name: an `i32` value reports `"i32"`, an `f64` reports `"f64"`, and so on through the fixed-width list — there is no generic `"number"` result. (See the exact-name table in [Heterogeneous unions and arrays](/language/09-advanced-types/03-heterogeneous-unions-and-arrays).)

For complete type widths, literal inference, indexing, checked arithmetic, and conversions, see [Native scalar types](/language/04-numbers) and [Numeric rules](/language/04-numbers/03-numeric-rules).
