---
title: "`number`"
---
`number` is CP3's general numeric type. It is a 64-bit floating-point value, similar in broad representation to JavaScript's `number`. It is useful for measurements, ratios, ordinary counters, and math-library operations. It is not an arbitrary-precision integer.

A floating-point number has finite precision. If exact integer values above the safe range matter, use a native integer type from the [native types chapter](../../../07-native-types/00-overview.md) and check its bounds. Do not convert a large exact integer through `number` and expect all low bits to survive.

The numeric literal syntax includes integer, hexadecimal (`0x`), binary (`0b`), and octal (`0o`) forms, with optional `_` separators; the type checker treats ordinary numeric expressions as `number` unless a supported native type context applies. Integer division of two ordinary `number` values remains numeric division; native integer division is a distinct operation.

```ts
const taxRate: number = 0.08;
const total = 125 * (1 + taxRate);
const flags = 0b0000_0101;
const mask = 0xff_00;
```
