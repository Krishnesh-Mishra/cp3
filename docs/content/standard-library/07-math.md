---
title: Math
---
## Definition

`std/math` is a pocket calculator with good manners. You hand it numbers; it hands back numbers. Nothing here touches files, screens, or the network — pure calculation in, pure calculation out.

Three ideas carry the whole chapter:

1. **A `number` is a floating-point value.** Think "a decimal with about 15–16 trustworthy digits", like a measuring tape that gets blurrier the longer it stretches. A result can be a whole number (`4`) while still being a float under the hood. That is why very large whole numbers lose their last digits: the tape is not fine enough out there.
2. **Angles are measured in radians here.** A radian is the "natural" angle unit of mathematics: a full turn is `2π` (about 6.28), a quarter turn is `π/2`. If your source data is in *degrees* (360° in a full turn), you must convert before calling the trig functions. Forgetting this is the most common trap in this chapter, and it produces confidently wrong answers.
3. **`random()` here is for games, not secrets.** It is fast and unpredictable-looking, but it is *pseudo*-random — a deterministic little machine producing look-alike randomness. Secrets belong to [crypto](./10-crypto/), full stop.

## Step 1: bring in the calculator

```ts
import math from "std/math";
```

Default import, closed surface: only the members listed in this chapter exist. Every parameter and result is a `number` in a typescript package and an `f64` in a native package — the one module where floats rule in both modes (see the [overview widths](./00-overview.md)).

## Step 2: the famous constants

A **constant** is a number with a name that never changes. Mathematics has a handful of recurring celebrities:

| Name | Value, roughly | What it is |
| --- | --- | --- |
| `PI` | 3.141592653589793 | Circumference ÷ diameter of any circle |
| `E` | 2.718281828459045 | The base of natural logarithms; growth's favorite number |
| `LN2` | 0.6931471805599453 | Natural log of 2 |
| `LN10` | 2.302585092994046 | Natural log of 10 |
| `LOG2E` | 1.4426950408889634 | Log base 2 of E |
| `LOG10E` | 0.4342944819032518 | Log base 10 of E |
| `SQRT1_2` | 0.7071067811865476 | Square root of one half |
| `SQRT2` | 1.4142135623730951 | Square root of 2 |

You will rarely type these yourself; they exist so formulas written in textbooks translate word-for-word. `NaN` note: none of these is ever `NaN`.

## Step 3: random() — look-alike randomness

```ts
math.random(); // a number in [0, 1) — 0 possible, 1 never
```

Step by step:

1. Each call returns a *different* value in the half-open interval `[0, 1)`: `0` can occur, `1` cannot.
2. The generator keeps its own hidden state (an xoshiro256+ generator), one per thread, seeded on first use.

To roll a six-sided die in plain words: "take the fraction, stretch it to six equal slices, drop the decimal part, add 1":

```ts
const die = math.floor(math.random() * 6) + 1; // 1..6
```

**Warning:** `random()` must never mint passwords, tokens, or keys. It is produced by a deterministic generator: the same seed produces the same sequence. Use `crypto.randomBytes` (chapter [10](./10-crypto/)) whenever an attacker might care.

## Step 4: picking and clamping

**`min(...values)` / `max(...values)`** — "the smallest/largest of these". Variadic means "any number of arguments":

```ts
math.min(4, 1, 9); // 1
math.max(4, 1, 9); // 9
```

**`pow(base, exponent)`** — "base raised to a power": `pow(2, 10)` is `1024`.

**`clamp(x, min, max)`** — "keep `x` inside the fence `[min, max]`". Below the fence → `min`; above → `max`; inside → `x` itself. Common pitfall: the bounds must be supplied *in order* (low first). Reversed bounds are your bug, not the function's — it does not sort them for you.

```ts
math.clamp(15, 0, 10);  // 10
math.clamp(-3, 0, 10);  // 0
math.clamp(5, 0, 10);   // 5
```

**`lerp(start, end, t)`** — *linear interpolation*, pronounced "lerp". Think of walking from `start` to `end`: `t = 0` means "still at the start line", `t = 1` means "arrived", `t = 0.5` means "halfway". Values outside `[0, 1]` simply keep walking past the end (extrapolation) — a feature when you want it, a bug when you forgot to `clamp` first.

```ts
math.lerp(10, 20, 0.25); // 12.5 — a quarter of the way from 10 to 20
math.lerp(10, 20, 1.5);  // 25   — walked past the end
```

## Step 5: gcd and lcm — whole-number helpers on float numbers

**`gcd(a, b)`** (greatest common divisor) finds the largest whole number dividing both inputs evenly — the "simplify this fraction" machine. **`lcm(a, b)`** (least common multiple) finds the smallest whole number both divide into — the "when do these two cycles line up?" machine.

```ts
math.gcd(12, 18); // 6
math.lcm(4, 6);   // 12
```

Honest limit: these operate on floats. While your inputs are exactly representable integers (comfortably below 2^53), they behave like integer math. Beyond that, the measuring-tape blur applies — do not build arbitrary-precision number theory on them.

## Step 6: rounding — four different knives

All four answers are whole-valued numbers; they differ in *which* whole number they pick:

| Function | Rule | `2.7` becomes | `-2.7` becomes |
| --- | --- | --- | --- |
| `floor(x)` | Round **down** (toward negative infinity) | `2` | `-3` |
| `ceil(x)` | Round **up** (toward positive infinity) | `3` | `-2` |
| `trunc(x)` | Chop the decimal part (toward zero) | `2` | `-2` |
| `round(x)` | Nearest whole; halves away from zero | `3` | `-3` |

A common error is treating `floor` and `trunc` as synonyms. They agree on positives and disagree on negative fractions: `floor(-1.2)` is `-2`, `trunc(-1.2)` is `-1`. In formal terms: `floor` rounds toward negative infinity, and `trunc` rounds toward zero.

## Step 7: roots, logs, and sizes

- **`abs(x)`** — distance from zero, sign erased: `abs(-7)` is `7`.
- **`sqrt(x)`** — square root: the number that squared gives `x`. Negative input follows the runtime's float rules (check with a test if your app feeds it untrusted values).
- **`cbrt(x)`** — cube root: `cbrt(27)` is `3`. Unlike `sqrt`, negative inputs are meaningful here.
- **`log(x)`, `log2(x)`, `log10(x)`** — logarithms: "to what power must I raise the base to get `x`?" Three bases: *e* (natural), 2, and 10.
- **`hypot(...values)`** — the length of a diagonal: square root of the sum of squares, computed carefully so big inputs do not overflow mid-calculation. `hypot(3, 4)` is `5` (the classic 3-4-5 triangle).
- **`sign(x)`** — just the direction: `-1`, `0`, or `1`. `sign(NaN)` stays `NaN` — "not a number" has no direction, and the function honestly says so.

## Step 8: angles — trig and its inverses

Direct trig (input in **radians**):

- **`sin(x)`, `cos(x)`, `tan(x)`** — sine, cosine, tangent.

Inverse trig (output in radians):

- **`asin(x)`, `acos(x)`** — defined only for `x` in `[-1, 1]`. Outside that, the float library decides (typically `NaN`); validate if your input is untrusted.
- **`atan(x)`** — defined everywhere; output hugs `[-π/2, π/2]`.
- **`atan2(y, x)`** — the form that preserves quadrant information: the angle of the point `(x, y)` around the origin, correct in all four quadrants, including on the axes. Common pitfall: using `atan(y / x)` and losing the quadrant. Always prefer `atan2` for directions.

Degrees → radians conversion, one idiom worth memorizing:

```ts
const radians = degrees * math.PI / 180;
```

## Step 9: hyperbolics, exp, and log1p

These are the "grown-up" cousins — same shapes as trig/log, stretched instead of curved:

| Function | Meaning |
| --- | --- |
| `sinh(x)`, `cosh(x)`, `tanh(x)` | Hyperbolic sine, cosine, tangent |
| `asinh(x)`, `acosh(x)`, `atanh(x)` | Their inverses (`atanh` needs `x` in `(-1, 1)`) |
| `exp(x)` | E raised to the power `x` — continuous growth |
| `log1p(x)` | Natural log of `1 + x`, computed accurately for tiny `x` where the naive formula loses digits |

`log1p` deserves its plain-words moment: when `x` is microscopic, `1 + x` rounds to nearly `1`, and `log` of that flatlines to `0`. `log1p` exists to keep those tiny differences honest. Reach for it whenever the interesting action happens near zero.

## Step 10: one worked example, end to end

```ts
import console from "std/console";
import math from "std/math";

// A tiny "game" calculation: a bouncing ball's speed profile.
const maxSpeed = 42;
const t = 0.25; // quarter of the way through the animation

const speed = math.lerp(0, maxSpeed, math.sin(t * math.PI / 2));
const clamped = math.clamp(speed, 0, maxSpeed);
const die = math.floor(math.random() * 6) + 1;

console.log("speed:", clamped);
console.log("die:", die);
console.log("hypotenuse of 3-4:", math.hypot(3, 4));
console.log("gcd(12, 18):", math.gcd(12, 18));
console.log("floor(-1.2):", math.floor(-1.2), "trunc(-1.2):", math.trunc(-1.2));
```

Expected output (the die roll varies; everything else is fixed):

```text
speed: 16.073517929257...
die: 1..6 (varies)
hypotenuse of 3-4: 5
gcd(12, 18): 6
floor(-1.2): -2 trunc(-1.2): -1
```

## How it works underneath

Every function here forwards to your platform's floating-point math library (the C++ `std::` float functions), so precision, domain errors (`sqrt` of a negative, `asin(2)`), and special values (`NaN`, infinities) follow that library. `random()` is the exception: no platform call — a per-thread xoshiro256+ generator with its own state. `gcd`/`lcm`/`clamp`/`lerp`/`hypot` are small formulas built from the primitives. There is no hidden big-integer machinery anywhere in this module.

## When floats bite

Three precision traps, honestly labeled:

1. **Equality.** `0.1 + 0.2 === 0.3` is `false` in floats — both sides are *approximations* that landed differently. Compare with a tolerance when money or physics is involved.
2. **Integer ceilings.** Whole numbers stop being exact past 2^53. If exactness matters, that is what native integer types ([native numeric types](../language/07-native-types/03-numeric-rules.md)) and typed arrays ([16](./16-typed-arrays.md)) are for — convert deliberately at the boundary, do not shuttle big integers back and forth through `number`.
3. **Near-zero logs.** Use `log1p` for tiny `x`; use `exp`'s family (`expm1` is *not* in this module) awareness when formulas hug zero. The module is deliberately small — if a function is missing, that is a boundary, not an oversight to paper over with approximations.

## API summary

| Member | One-line meaning |
| --- | --- |
| `PI`, `E`, `LN2`, `LN10`, `LOG2E`, `LOG10E`, `SQRT1_2`, `SQRT2` | The famous constants |
| `random()` | Pseudo-random in `[0, 1)` — never for secrets |
| `min(...)`, `max(...)` | Smallest / largest of the arguments |
| `pow(base, exp)` | Exponentiation |
| `clamp(x, lo, hi)` | Keep `x` inside `[lo, hi]` (bounds in order) |
| `lerp(start, end, t)` | Walk from `start` to `end`; `t` outside `[0,1]` extrapolates |
| `gcd(a, b)`, `lcm(a, b)` | Common divisor / multiple (float-exact range only) |
| `floor`, `ceil`, `round`, `trunc` | Four ways to land on a whole number |
| `abs`, `sqrt`, `cbrt` | Distance, square root, cube root |
| `log`, `log2`, `log10`, `log1p` | Logarithms (bases e, 2, 10; `log1p` accurate near 0) |
| `sin`, `cos`, `tan` | Trig in **radians** |
| `asin`, `acos`, `atan`, `atan2` | Inverse trig in radians; prefer `atan2` for directions |
| `sinh`, `cosh`, `tanh`, `asinh`, `acosh`, `atanh` | Hyperbolic family |
| `exp(x)` | E to the power `x` |
| `hypot(...)` | Diagonal length, overflow-safe |
| `sign(x)` | `-1`, `0`, `1` (NaN stays NaN) |

## Recap

1. `std/math` is pure float calculation; angles are radians; `random()` is a game-grade pseudo-random generator.
2. Constants are textbook names for recurring numbers.
3. `clamp` needs ordered bounds; `lerp` extrapolates outside `[0, 1]` on purpose.
4. `floor` rounds toward negative infinity and `trunc` rounds toward zero — they differ on negatives.
5. `atan2(y, x)` for directions; convert degrees with `× PI / 180`.
6. Floats blur large integers and near-zero details — know the limits, and use native integers when exactness is the requirement.

Next: [Date](./08-date/) — points in time, done honestly.
