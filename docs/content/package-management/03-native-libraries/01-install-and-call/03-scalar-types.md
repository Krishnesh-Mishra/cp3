---
title: "Numbers and return types"
---

## Definition

A **scalar** holds a single value, such as an integer or a floating-point measurement. Read a function's arguments and its result separately. For example, a sensor might accept an unsigned channel number and return a temperature.

```c
double temperature(unsigned int channel);
```

```ts
const channel: u32 = 2;
const reading: f64 = sdk.temperature(channel);
```

The `u` in `u32` means unsigned, so the channel cannot be negative. A temperature may include a fractional part. The `double` result therefore becomes `f64`. If a value already has a different numeric type, check its range before converting it with `parseTo<T>`.

## Numeric declarations

| C declaration | CP3 type |
| --- | --- |
| `signed char`, `unsigned char` | `i8`, `u8` on an eight-bit byte target |
| `short`, `unsigned short` | Usually `i16`, `u16` |
| `int`, `unsigned int` | Usually `i32`, `u32` |
| `long`, `unsigned long` | The corresponding signed or unsigned width on the target |
| `long long`, `unsigned long long` | Usually `i64`, `u64` |
| `size_t`, `ptrdiff_t` | `usize`, `isize` |
| `float`, `double` | `f32`, `f64` |
| `bool` | `bool` |
| `void` as a return type | No returned value, unless the binding exposes an output parameter |

Plain `char` follows the target's signedness. For code you build on several platforms, check the generated signature for each target. In particular, a 64-bit address space does not guarantee a 64-bit `long`.

## Extended precision

On supported targets, `__int128` and `unsigned __int128` correspond to `i128` and `u128`. A toolchain with IEEE binary128 support can expose `long double` and `__float128` as `f128`. A library that uses a narrower `long double` still computes with its own precision. Choosing `--long-double-as-f64` at installation exposes supported scalar arguments and results as `f64`, with a possible loss of precision.

## Types across a package boundary

An `i32` exported from a CP3 package remains an `i32` for the caller. Choose a public type that covers the full range of the native result. For example, keep an exact 64-bit identifier as `u64` throughout the package. If another system needs text, see [exact integers and decimal text](/language/04-numbers/04-exact-integers-and-decimal-text/).

## Next step

[Status codes and global variables](./04-status-and-globals.md) — Check a named result and read or change a library setting.
