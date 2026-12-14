---
title: Floating-point APIs
---

`f64` is CP3's double-precision floating-point type. Decimal literals default to `f64` when there is no more specific type context.

| API | Result |
| --- | --- |
| `parseTo<f64>(text)` | Checks the full input and returns an `f64`. |
| `isNaN(value: f64)` | Tests whether a value is `NaN`. |
| `isFinite(value: f64)` | Tests whether a value is finite. |
| `x.toFixed(digits?: f64)` | Returns a string in fixed-point notation. |
| `x.toPrecision(precision?: f64)` | Returns a string with the requested significant digits. |
| `x.toExponential(digits?: f64)` | Returns a string in exponential notation. |
| `x.toString(radix?: f64)` | Formats a value in the requested radix. |
| `x.toLocaleString()` | Formats a decimal string with thousands grouping. |

`NaN` and `Infinity` are predefined `f64` values. See [checked conversions](../../language/99-global-builtins/01-numbers-text-and-conversions.md) and [Numeric types in every CP3 project](../../language/07-native-types/01-project-type-system.md).
