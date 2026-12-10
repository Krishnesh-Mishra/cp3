---
title: "scene"
description: "Tree depth 4, 1..4 kids, 16 frames animate + update. Emit count, total. Run: python benchmarks/runner/runbenchmark.py --only scene"
---
Tree depth 4, 1..4 kids, 16 frames animate + update. Emit count, total.
Run: `python benchmarks/runner/run_benchmark.py --only scene`

## Results

_Updated 2026-12-03T23:52:08 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ scene  expected = 23
4747 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       10.43     9.97   86.96  127.8  1.37x faster      4.3       60
  cpp         14.17     9.96   102.7  120.3  1.01x faster      4.7       54
  cp3         14.34    11.97   212.0  153.5      baseline      5.2      532
  rust        16.26    12.19   245.8  187.5  1.13x slower      3.7      842
  go          18.62    13.97   287.6  189.4  1.30x slower      5.4     1752
  python      40.52    33.00   76.26   29.2  2.83x slower     11.1        -
  js          61.45    58.40   79.94   11.1  4.29x slower     35.5        -
  java        73.05    65.62   98.47   15.6  5.10x slower     38.9        2
    ✓  output verified: 8/8 match oracle '23\n4747'
```
