---
title: Math
---
`std/math` provides numeric constants and mathematical functions for CP3 `number` values. Import it as a default import; the binding name is `math`:

```ts
import math from "std/math";
```

All operations use 64-bit floating-point values; the namespace is closed to the members below. `math.random()` is not cryptographically secure; secret material requires [`std/crypto`](./crypto.md). Numeric widths: in a `"native"` project every parameter and result on this page is `f64` (including `min`/`max`/`gcd`/`lcm`/`clamp`/`lerp`/`hypot` and the constants); in a `"typescript"` project they are `number`. The full treatment is in the [math guide](/standard-library/07-math); this page is a lookup table.

## Constants

| Name | Type | What it is |
| --- | --- | --- |
| `PI` | `number` | The circle constant: circumference divided by diameter (about 3.14159…). |
| `E` | `number` | Euler's number, the base of natural logarithms (about 2.71828…). |
| `LN2` | `number` | The natural logarithm of 2. |
| `LN10` | `number` | The natural logarithm of 10. |
| `LOG2E` | `number` | The base-2 logarithm of Euler's number. |
| `LOG10E` | `number` | The base-10 logarithm of Euler's number. |
| `SQRT1_2` | `number` | The square root of one half. |
| `SQRT2` | `number` | The square root of 2. |

## Choosing, powers and mixing

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `random` | `random(): number` | — | `number` | A made-up number in `[0, 1)` — 0 possible, 1 never. Fine for games; never for secrets. |
| `min` | `min(...values: number[]): number` | Any number of values | `number` | The smallest of them all. |
| `max` | `max(...values: number[]): number` | Any number of values | `number` | The largest of them all. |
| `pow` | `pow(base: number, exponent: number): number` | The base and the exponent | `number` | The base raised to the exponent (`pow(2, 3)` is 8). |
| `clamp` | `clamp(x: number, min: number, max: number): number` | A value and its lowest/highest allowed bounds | `number` | Keeps `x` inside `[min, max]`: below the floor becomes the floor, above the ceiling becomes the ceiling. The bounds are used as given — CP3 does not swap them for you. |
| `lerp` | `lerp(start: number, end: number, t: number): number` | Start, end, and a blend factor | `number` | Linear interpolation: `t` of 0 gives `start`, 1 gives `end`, 0.5 the halfway point. Values outside `[0, 1]` extrapolate past the ends. |
| `hypot` | `hypot(...values: number[]): number` | Any number of values | `number` | The square root of the sum of their squares — the length of a multi-dimensional stick — computed without intermediate overflow. |
| `gcd` | `gcd(a: number, b: number): number` | Two numbers | `number` | Their greatest common divisor (the biggest whole number dividing both). Exact only while the inputs are exactly representable. |
| `lcm` | `lcm(a: number, b: number): number` | Two numbers | `number` | Their least common multiple (the smallest number both divide into). Same exactness note as `gcd`. |

## Rounding to whole numbers

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `floor` | `floor(x: number): number` | A number | `number` | Rounds **down** to the nearest whole number: `floor(-1.2)` is `-2`. |
| `ceil` | `ceil(x: number): number` | A number | `number` | Rounds **up** to the nearest whole number. |
| `round` | `round(x: number): number` | A number | `number` | Rounds to the nearest whole number (halves follow the runtime's rule). |
| `trunc` | `trunc(x: number): number` | A number | `number` | Simply chops off the fractional part, toward zero: `trunc(-1.2)` is `-1`. |

## Roots, logarithms and angles

All angles are in **radians** (3.14159… ≈ a half-turn).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `sqrt` | `sqrt(x: number): number` | A number | `number` | Its square root. |
| `cbrt` | `cbrt(x: number): number` | A number | `number` | Its cube root. |
| `abs` | `abs(x: number): number` | A number | `number` | Just the number without its sign (`abs(-3)` is 3). |
| `log` | `log(x: number): number` | A number | `number` | Natural logarithm (base *e*). |
| `log2` | `log2(x: number): number` | A number | `number` | Base-2 logarithm. |
| `log10` | `log10(x: number): number` | A number | `number` | Base-10 logarithm. |
| `sin` | `sin(x: number): number` | An angle in radians | `number` | Sine of the angle. |
| `cos` | `cos(x: number): number` | An angle in radians | `number` | Cosine of the angle. |
| `tan` | `tan(x: number): number` | An angle in radians | `number` | Tangent of the angle. |
| `asin` | `asin(x: number): number` | A value in `[-1, 1]` | `number` | The angle (in radians) whose sine is `x`. The reverse of `sin`. |
| `acos` | `acos(x: number): number` | A value in `[-1, 1]` | `number` | The angle whose cosine is `x`. |
| `atan` | `atan(x: number): number` | A number | `number` | The angle whose tangent is `x`. |
| `atan2` | `atan2(y: number, x: number): number` | The vertical and horizontal parts of a direction | `number` | The angle of the direction pointing at `(x, y)`, in radians — the two-argument answer that knows which quadrant you mean. |
| `sinh` | `sinh(x: number): number` | A number | `number` | Hyperbolic sine (the curved cousin of sine). |
| `cosh` | `cosh(x: number): number` | A number | `number` | Hyperbolic cosine. |
| `tanh` | `tanh(x: number): number` | A number | `number` | Hyperbolic tangent. |
| `asinh` | `asinh(x: number): number` | A number | `number` | Inverse hyperbolic sine (undoes `sinh`). |
| `acosh` | `acosh(x: number): number` | A number (1 or more) | `number` | Inverse hyperbolic cosine. |
| `atanh` | `atanh(x: number): number` | A value in `(-1, 1)` | `number` | Inverse hyperbolic tangent. |
| `exp` | `exp(x: number): number` | A number | `number` | *e* raised to the power `x` — the reverse of `log`. |
| `log1p` | `log1p(x: number): number` | A number | `number` | `ln(1 + x)`, computed carefully so tiny `x` values stay accurate. |
| `sign` | `sign(x: number): number` | A number | `number` | Just its sign: `-1`, `0`, or `1` (`NaN` stays `NaN`). |

Outside their expected ranges, these follow the usual floating-point math library (results may be `NaN` or infinity; inputs must be checked where the application requires a stricter policy). A result that happens to be a whole number is still a decimal `number`; for exact fixed-width integer work, use the native integer types.

Behavior details: [math guide](/standard-library/07-math)
