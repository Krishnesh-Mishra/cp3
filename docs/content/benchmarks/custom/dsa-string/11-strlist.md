---
title: "strlist"
description: "Generate text word by word (seed 12345, len 3+r%18), split, 4 passes sum len+first+last byte. Emit count, total."
---
Generate text word by word (seed 12345, len 3+r%18), split, 4 passes sum len+first+last byte. Emit count, total.

Run: `python benchmarks/runner/run_benchmark.py --only strlist`

## Results

_Updated 2026-12-03T23:50:35 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ strlist  expected = 100000
92177148 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         22.97    20.38   81.22   61.8   3.06x faster      9.2       50
  rust        25.99    23.56   237.7  142.8   2.70x faster      9.6      841
  go          30.06    22.92   416.0  182.6   2.34x faster     15.7     1751
  cp3         70.19    69.26   266.3   72.4       baseline     14.4      544
  java        123.9    104.0   131.2    6.0   1.77x slower     53.4        1
  js          292.3    280.5   312.6    4.0   4.16x slower     84.0        -
  python      833.0    815.1   903.5    3.3  11.87x slower     19.0        -
    ✓  output verified: 7/7 match oracle '100000\n92177148'

gate: BIG WARN (fix this): strlist: cp3 70 ms is 3.06x cpp (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 70 ms is 2.70x rust (26 ms), tripwire 1.20x
gate: BIG WARN (fix this): strlist: cp3 70 ms is 2.34x go (30 ms), tripwire 1.00x
```
