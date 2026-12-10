---
title: "dp-algorithms"
description: "Four hand-written dynamic-programming phases share one running total, folded with total = (total 31 + value) % 65521 (MOD = 65521) after each phase (and, in phase D, for each..."
---
Four hand-written dynamic-programming phases share one running total,
folded with `total = (total * 31 + value) % 65521` (`MOD = 65521`) after
each phase (and, in phase D, for each folded element). Each phase
regenerates its input fresh from an xorshift64 stream seeded with
`555` (`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, taken as
`r = xs_next(r)` then `code = r % m`). Every entry uses the same stream
regeneration, generation order, full flat DP tables indexed `i * W + j`,
loop orders, explicit comparisons, folds and output; no library
DP/edit-distance code is used, only basic arrays and I/O.

Phase A (LCS): strings `s`, `t` of length 700 each, codes `next % 20`
(`s` drawn first, then `t`). Full table 701 x 701: for `i` in 1..700,
`j` in 1..700, `dp[i][j] = dp[i-1][j-1] + 1` if `s[i-1] == t[j-1]`, else
the larger of `dp[i-1][j]` and `dp[i][j-1]` (compared explicitly).
Fold `dp[700][700]` (= 246).

Phase B (edit distance): strings `a`, `b` of length 400 each, codes
`next % 26` (`a` first, then `b`). Full table 401 x 401 with
`dp[i][0] = i` and `dp[0][j] = j`; `cost` is 0 if `a[i-1] == b[j-1]`
else 1, and the minimum of `dp[i-1][j] + 1`, `dp[i][j-1] + 1`,
`dp[i-1][j-1] + cost` is computed by explicit comparisons in that
order. Fold `dp[400][400]` (= 360).

Phase C (knapsack): `n = 300` items drawn per item in order,
`w = 1 + (next % 50)` then `v = 1 + (next % 100)`, weights and values
stored in arrays; capacity `W = 3000`. Full table 301 x 3001: for
`i` in 1..300, `cap` in 0..3000, if `w_i <= cap` take the larger of
`dp[i-1][cap]` and `dp[i-1][cap - w_i] + v_i` (compared explicitly),
else `dp[i-1][cap]`. Fold `dp[300][3000]` (= 10663).

Phase D (Floyd-Warshall): `N = 110`, flat `N x N` table initialised to
`INF = 1000000000` with diagonal 0. Edges are drawn for `i` in 0..N-1
over targets `[(i+1) % N, (i*7+3) % N, (i*13+29) % N]` in that listed
order: if `j != i`, draw `w = 1 + (next % 97)` from the continuing
stream and keep it if smaller than `dist[i*N+j]`. Relaxation loops
`k`, `i`, `j` in that order, updating `dist[i*N+j]` when
`dist[i*N+k] + dist[k*N+j]` (computed in `i64`) is smaller. Fold is
over row 0 only: for `i` in 0..N-1,
`total = (total * 31 + (dist[i] % 65521)) % 65521`.

Forced syntax/representation differences only, no algorithmic
deviations: cp3 uses flat `i64[]` tables filled with `push(0)` /
`push(INF)`, typed `i64` counters and widths, and converts each `u64`
stream code with `parseTo<i64>`; Goose uses flat `i64[>..]` arrays with
the same computed strides (push-filled, inline `while` loops with
`i64` counters) and unrolls the three Floyd target formulas in the
listed order instead of looping over a 3-element array; Java
reproduces the `u64` bit pattern with signed `long`, `>>>` and
`Long.remainderUnsigned`; JavaScript reproduces the `u64` stream with
`BigInt` masked to 64 bits (codes and DP values, all small, are plain
Numbers); Python masks the xorshift explicitly to 64 bits; Rust uses
`usize` counters for indexing with `i64` table values.

Expected stdout (2 lines): `4` then `22759`.
Run: `python benchmarks/runner/run_benchmark.py --only dp-algorithms`

## Results

_Updated 2026-12-09T14:38:25 by `python benchmarks/runner/run_benchmark.py --only dp-algorithms --reps 3`._

```text
  * dp-algorithms  expected = 4
22759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.02    16.56   307.2  147.6  8.32x faster      7.2      843
  cpp         18.04    17.94   89.62   98.8  7.85x faster      8.4       22
  go          22.47    22.14   629.6  156.0  6.30x faster     17.2     1752
  goose       28.89    23.08   170.1  112.5  4.90x faster     11.2       59
  js          86.94    85.67   89.36    2.2  1.63x faster     51.8        -
  java        110.2    103.9   125.2    9.7  1.29x faster     51.9        3
  cp3         141.7    26.27   144.6   64.8      baseline     21.5      540
  python      517.9    499.8   525.6    2.6  3.66x slower     41.3        -
    +  output verified: 8/8 match oracle '4\n22759'

gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 7.85x cpp (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 8.32x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 6.30x go (22 ms), tripwire 1.00x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 1.63x js (87 ms), tripwire 1.00x
gate: BIG WARN (fix this): dp-algorithms: cp3 142 ms is 1.29x java (110 ms), tripwire 1.00x
```
