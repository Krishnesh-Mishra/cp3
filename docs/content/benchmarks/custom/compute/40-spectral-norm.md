---
title: "spectral-norm"
description: "With N = 400 and 0-based indexes, define"
---
With `N = 400` and 0-based indexes, define

```text
A(i, j) = 1.0 / (((i + j) * (i + j + 1)) / 2 + i + 1)
```

where the denominator is computed in integer arithmetic and the division
is then done in `f64`. Starting from `u[i] = 1`, repeat 10 times, always
with `i` as the outer loop and `j` inner, each sum accumulated
sequentially from `0.0` in increasing `j`:

```text
v[i] = sum_j A(j, i) * u[j]    (v = A^T * u)
u[i] = sum_j A(i, j) * v[j]    (u = A * v)
```

`A` is evaluated on the fly in the inner loops; no matrix is stored.
Then `norm = sqrt(sum(u[i] * u[i]))` (sequential sum, `u[i] * u[i]`, no
`pow`), and the integer checksum folds, in order:

```text
q     = int(norm * 1e12)                       (truncation)
total = (total * 31 + (q % 65521)) % 65521
t     = int(abs(u[i]) * 1e9) % 65521           (per element, i in order)
total = (total * 31 + t) % 65521
```

Every entry is this same loop order with the same fold order, so the
total only matches if every partial sum is bit-identical. All values
stay in range (`norm * 1e12` is about `2.6e14`, below `2^53`), so the
truncating conversions are exact in every entry.

Expected stdout (exactly 2 lines): `400` then `31062`.
Run: `python benchmarks/runner/run_benchmark.py --only spectral-norm`

## Language notes

- cpp: `std::vector<double>`; `std::sqrt`, `std::abs`;
  `static_cast<std::int64_t>` truncates.
- rust: `Vec<f64>`; `f64::sqrt`, `f64::abs`; `as i64` truncates. The
  `i64` loop counters are cast to `usize` only where used as indexes.
- go: `[]float64` with `int` indexes; `math.Sqrt`, `math.Abs`;
  `int64(...)` truncates.
- java: `double[]` with `int` indexes; `Math.sqrt`, `Math.abs`;
  `(long)` casts truncate.
- python: `array('d')` (stdlib C doubles); `math.sqrt`, `abs`, `int()`
  truncates.
- cp3: flat `f64[]` arrays pre-filled by `push` with typed `i64`
  counters, like the `i64[]` matrix entry. The integer denominator is
  converted with `parseTo<f64>` and each quantized term with
  `parseTo<i64>(Math.trunc(...))`. The scale literals are written out
  (`1000000000000.0`, `1000000000.0`); they are exactly the `f64` values
  of `1e12` and `1e9`.
- js: `Float64Array`; `Math.sqrt`, `Math.abs`, `Math.trunc`. Indexes and
  totals are plain numbers: the denominator intermediates are integers
  far below `2^53`, and every quantized value is below `2^53`, so the
  plain-number fold is exact.
- goose: flat `f64[>..]` arrays pre-filled by `push`, with the constants
  `400`, `10` and `65521` written as literals, and the scale literals
  written out as above. `sqrt` comes from `import math;` (`std` has
  `abs(f64)`); `as i64` truncates. The `(den as f64)` cast draws a
  "redundant `as f64`" warning because an `i64` converts to `f64`
  implicitly there; it is kept to make the integer-then-`f64` division
  explicit.

## Results

_Updated 2026-12-09T15:15:50 by `python benchmarks/runner/run_benchmark.py --only spectral-norm --reps 3`._

```text
  * spectral-norm  expected = 400
31062 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       19.55    17.37   157.9  124.0  8.54x faster      4.3       58
  rust        19.85    17.64   305.2  144.8  8.41x faster      4.7      839
  cpp         24.52    23.31   124.3  101.0  6.81x faster      4.4       20
  go          28.45    20.06   664.7  155.5  5.87x faster      6.0     1751
  js          83.49    82.05   93.56    7.3  2.00x faster     40.5        -
  java        124.1    92.03   140.6   20.8  1.34x faster     39.8        1
  cp3         167.0    27.90   198.7   69.3      baseline      6.4      545
  python      652.8    644.7   662.9    1.4  3.91x slower     11.6        -
    +  output verified: 8/8 match oracle '400\n31062'

gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 6.81x cpp (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 8.41x rust (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 5.87x go (28 ms), tripwire 1.00x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 2.00x js (83 ms), tripwire 1.00x
gate: BIG WARN (fix this): spectral-norm: cp3 167 ms is 1.34x java (124 ms), tripwire 1.00x
```
