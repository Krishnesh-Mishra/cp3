---
title: "small-array-churn"
description: "Three million calls each return a fresh three-element array. The caller reads all three values and adds them to one checksum. Every implementation prints 13500004500000. Use..."
---
Three million calls each return a fresh three-element array. The caller reads
all three values and adds them to one checksum. Every implementation prints
`13500004500000`. Use each language's ordinary growable array where available.
The benchmark permits each compiler to inline the helper and eliminate
allocations it can prove safe.

## Results

_Updated 2026-12-03T23:41:58 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ small-array-churn  expected = 13500004500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose        8.20     7.79   68.19  134.1   3.06x faster      3.9       56
  go           9.53     8.92   376.1  250.9   2.63x faster      5.7     1750
  rust         9.64     8.34   239.7  215.9   2.60x faster      4.4      838
  cp3         25.09    24.50   255.1  132.3       baseline      6.3      512
  java        65.34    64.68   71.92    3.3   2.60x slower     46.1        1
  js          67.54    66.65   72.40    2.5   2.69x slower     40.7        -
  cpp         117.5    116.1   212.8   23.5   4.68x slower      4.7       20
  python      456.6    449.5   674.9   14.3  18.20x slower     11.0        -
    ✓  output verified: 8/8 match oracle '13500004500000'

gate: note: small-array-churn: cp3 25.1 ms vs rust 9.6 ms is noise-scale, ratio not gated
gate: note: small-array-churn: cp3 25.1 ms vs go 9.5 ms is noise-scale, ratio not gated
```
