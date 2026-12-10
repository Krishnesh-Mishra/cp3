---
title: "particles"
description: "N=5000 particles, STEPS=50, dt=0.0625, g=8.0 (all binary32). Emit count and quantized checksum. Run: python benchmarks/runner/runbenchmark.py --only particles"
---
N=5000 particles, STEPS=50, dt=0.0625, g=8.0 (all binary32). Emit count and quantized checksum.
Run: `python benchmarks/runner/run_benchmark.py --only particles`

## Results

_Updated 2026-12-03T23:51:25 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ particles  expected = 5000
28315536 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.84    11.48   237.8  188.4   1.17x faster      4.6      840
  goose       13.14    10.52   103.9  129.7   1.14x faster      4.4       61
  cpp         14.78    12.19   94.10  107.2   1.01x faster      3.6       49
  cp3         14.98    14.05   232.2  152.2       baseline      5.4      562
  go          17.54    10.54   368.8  208.6   1.17x slower      6.0     1751
  js          88.49    75.50   112.2   13.5   5.91x slower     41.0        -
  java        107.3    97.40   129.5    9.8   7.17x slower     38.3        1
  python      461.9    438.4   488.4    4.1  30.84x slower     12.1        -
    ✓  output verified: 8/8 match oracle '5000\n28315536'

gate: WARN particles: cp3 15 ms is 1.17x rust (13 ms), watch 1.05x
```
