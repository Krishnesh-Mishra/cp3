---
title: "calc"
description: "Generate 5000 expressions (seed 12345, xorshift64), every 4th corrupted. Parse and evaluate each; fold valid results. Emit okcount, errcount, total. Run: python..."
---
Generate 5000 expressions (seed 12345, xorshift64), every 4th corrupted. Parse and evaluate each; fold valid results. Emit ok_count, err_count, total.
Run: `python benchmarks/runner/run_benchmark.py --only calc`

## Results

_Updated 2026-12-03T23:51:11 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ calc  expected = 3750
1250
580458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       11.74    10.90   103.5  138.7  1.19x faster      3.1       61
  cpp         12.35    11.53   103.3  133.0  1.13x faster      4.7       63
  rust        12.77     8.90   218.0  198.8  1.09x faster      4.8      843
  cp3         13.98    12.67   224.9  155.5      baseline      6.3      522
  go          15.42    11.60   332.5  213.6  1.10x slower      4.3     1754
  python      78.74    76.70   115.9   15.2  5.63x slower     11.6        -
  js          85.41    73.76   104.4   11.9  6.11x slower     44.4        -
  java        101.7    93.63   143.3   16.0  7.28x slower     41.8        2
    ✓  output verified: 8/8 match oracle '3750\n1250\n580458'

gate: WARN calc: cp3 14 ms is 1.13x cpp (12 ms), watch 1.05x
gate: WARN calc: cp3 14 ms is 1.09x rust (13 ms), watch 1.05x
```
