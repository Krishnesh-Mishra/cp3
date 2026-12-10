---
title: "interp"
description: "Expr tree depth 4, eval 8 passes with pass index at leaves. Emit count, total. Run: python benchmarks/runner/runbenchmark.py --only interp"
---
Expr tree depth 4, eval 8 passes with pass index at leaves. Emit count, total.
Run: `python benchmarks/runner/run_benchmark.py --only interp`

## Results

_Updated 2026-12-03T23:50:45 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ interp  expected = 24
914237 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cpp         15.56    13.43   85.14   95.2  1.04x faster      3.3       51
  cp3         16.14    14.65   207.7  142.5      baseline      6.1      518
  python      41.04    37.20   69.24   24.2  2.54x slower     11.1        -
  js          70.29    61.66   82.26   10.7  4.35x slower     35.4        -
  java        72.15    67.40   87.76    7.8  4.47x slower     38.8        1
    ✓  output verified: 5/5 match oracle '24\n914237'
```
