---
title: "graph-bfs"
description: "nv=50000, ne=nv8, sources=4, seed 12345, xorshift64. Emit (nv+ne), total dist sum."
---
nv=50000, ne=nv*8, sources=4, seed 12345, xorshift64. Emit (nv+ne), total dist sum.

Run: `python benchmarks/runner/run_benchmark.py --only graph-bfs`

## Results

_Updated 2026-12-03T23:50:13 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ graph-bfs  cross-check only (no oracle yet) | graph-bfs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          32.46    26.05   388.9  166.4   1.97x faster     12.6     1751
  rust        35.63    33.76   233.3  112.7   1.79x faster     10.5      841
  cpp         45.10    40.54   130.2   51.0   1.41x faster      9.8       51
  cp3         63.79    51.37   333.5   89.6       baseline     17.9      529
  java        161.4    155.2   182.8    4.6   2.53x slower     73.2        1
  js          267.7    251.4   280.8    3.5   4.20x slower     85.9        -
  python      770.4    725.6   861.4    5.1  12.08x slower     32.9        -
    ✓  output verified: 7/7 match across languages

gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.41x cpp (45 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.79x rust (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-bfs: cp3 64 ms is 1.97x go (32 ms), tripwire 1.00x
```
