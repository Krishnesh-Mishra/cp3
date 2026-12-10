---
title: "matrix"
description: "Flat row-major i64 matrices with N = 128 (N N = 16384 elements), index i N + j everywhere:"
---
Flat row-major `i64` matrices with `N = 128` (`N * N = 16384` elements),
index `i * N + j` everywhere:

```text
A[i*N+j] = ((i*31 + j*7  + 3)  % 10007) - 5000
B[i*N+j] = ((i*17 + j*13 + 11) % 10007) - 5000
```

Compute `C = A * B` with the naive triple loop in i-j-k order
(`i` outermost, then `j`, then `k` innermost), `C` starting at zero:

```text
for i in 0..N-1:
  for j in 0..N-1:
    for k in 0..N-1:
      C[i*N+j] += A[i*N+k] * B[k*N+j]
```

Then fold `C` in index order into `total` (starting at 0), transpose
(`CT[j*N+i] = C[i*N+j]`, loops `i` then `j`), and fold `CT` the same way
into the same running `total`:

```text
v = ((x % 65521) + 65521) % 65521
total = (total * 31 + v) % 65521
```

Every entry is this same naive loop: no blocking/tiling, no BLAS or
library multiply, and no per-language loop reordering, so the cache
behaviour of the identical i-j-k order (strided `B[k*N+j]` in the inner
loop) is measured as-is. Products and sums fit in `i64`
(|entries| \<= 5006, so |C| \<= 128 * 5006 * 5006), and the result
exceeds the `i32` range, so all entries use a 64-bit integer type.

Expected stdout (exactly 2 lines): `128` then `12922`.
Run: `python benchmarks/runner/run_benchmark.py --only matrix`

## Language notes

- cpp: `std::vector<std::int64_t>`.
- rust: `Vec<i64>`; the `i64` loop counters are cast to `usize` only
  where used as indexes.
- go: `[]int64`.
- java: `long[]`.
- python: `array('q')` (stdlib signed 64-bit typed array).
- cp3: flat `i64[]` arrays with typed `i64` counters. `i64[]` grows by
  `push`, so the arrays are pre-filled with zeros by push and then
  assigned by index, exactly like the other entries.
- js: `BigInt64Array` (the 64-bit typed array) with a `BigInt` fold
  total; loop indexes are plain numbers. The final total is printed
  with `toString()` because Node's `console.log` on a `BigInt` appends
  an `n` suffix.
- goose: flat `i64[>..]` arrays pre-filled with zeros by `push`, then
  assigned by index `i * 128 + j` with the same formulas and loops;
  the constants `128`, `16384` and `65521` are written as literals.

## Results

_Updated 2026-12-09T14:36:41 by `python benchmarks/runner/run_benchmark.py --only matrix --reps 3`._

```text
  * matrix  expected = 128
12922 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        14.63    10.47   294.9  152.8  8.33x faster      4.9      839
  goose       14.98    14.68   141.7  128.2  8.14x faster      3.5       58
  cpp         16.73    16.60   129.1  119.9  7.28x faster      4.1       21
  go          20.21    19.83   464.8  152.6  6.03x faster      6.0     1750
  js          105.6    89.17   108.3   10.3  1.15x faster     41.0        -
  java        113.1    110.7   127.7    7.9  1.08x faster     39.2        1
  cp3         121.9    21.86   172.5   72.7      baseline      7.6      528
  python      737.7    605.5   779.0   12.8  6.05x slower     12.0        -
    +  output verified: 8/8 match oracle '128\n12922'

gate: BIG WARN (fix this): matrix: cp3 122 ms is 7.28x cpp (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 8.33x rust (15 ms), tripwire 1.20x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 6.03x go (20 ms), tripwire 1.00x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 1.15x js (106 ms), tripwire 1.00x
gate: BIG WARN (fix this): matrix: cp3 122 ms is 1.08x java (113 ms), tripwire 1.00x
```
