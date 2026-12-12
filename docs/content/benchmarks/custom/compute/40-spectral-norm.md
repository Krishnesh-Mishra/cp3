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

_Updated 2026-12-12T20:10:00 by `python benchmarks/runner/run_benchmark.py --only spectral-norm --reps 5`._

```text
  * spectral-norm  expected = 400
31062 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        18.22    15.22   190.5  139.0   1.08x faster      5.1      839
  cpp         18.59    15.04   89.67   99.2   1.06x faster      5.2       20
  cp3         19.61    17.12   296.4  121.2       baseline      6.0      556
  goose       23.64    17.38   85.35   82.4   1.21x slower      3.9       58
  go          31.59    28.74   386.3  152.9   1.61x slower      6.2     1751
  js          75.54    70.89   117.5   23.4   3.85x slower     60.2        -
  java        102.4    89.41   109.2    8.1   5.22x slower     39.9        1
  python      632.1    625.7   677.6    3.4  32.24x slower     11.7        -
    +  output verified: 8/8 match oracle '400\n31062'

gate: WARN spectral-norm: cp3 20 ms is 1.06x cpp (19 ms), watch 1.05x
gate: WARN spectral-norm: cp3 20 ms is 1.08x rust (18 ms), watch 1.05x
```
