---
title: "tree-walk"
description: "Binary tree with value per node, built once, summed 8 passes with pass index folded in."
---
Binary tree with value per node, built once, summed 8 passes with pass index folded in.

Constants: DEPTH = 13, seed = 12345, xorshift64, value = xs_mod(seed, 1000).
Counts: `count = 2^(DEPTH+1)-1` then `total`.
Run: `python benchmarks/runner/run_benchmark.py --only tree-walk`

## Results

_Updated 2026-12-03T23:49:52 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ tree-walk  expected = 16383
66134180 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          10.39     9.02   376.2  245.0  2.24x faster      6.1     1752
  rust        13.93    11.83   231.9  191.9  1.67x faster      4.8      841
  cpp         18.01    12.29   118.4  114.1  1.29x faster      4.7       71
  cp3         23.31    21.90   223.2  129.0      baseline      7.6      516
  python      71.40    67.17   105.9   15.6  3.06x slower     12.6        -
  js          76.54    70.45   129.4   22.0  3.28x slower     43.8        -
  java        93.26    76.82   98.01    7.8  4.00x slower     39.1        1
    ✓  output verified: 7/7 match oracle '16383\n66134180'

gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 1.29x cpp (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 1.67x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): tree-walk: cp3 23 ms is 2.24x go (10 ms), tripwire 1.00x
```
