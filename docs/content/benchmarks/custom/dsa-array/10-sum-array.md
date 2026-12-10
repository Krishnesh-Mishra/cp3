---
title: "sum-array"
description: "Flat array of N scalars scanned PASSES times. Nothing plays to a DSA strength; a dead heat here is the evidence that the harness measures the algorithm, not the toolchain."
---
Flat array of N scalars scanned PASSES times. Nothing plays to a DSA
strength; a dead heat here is the evidence that the harness measures the
algorithm, not the toolchain.

Constants: N = 4_000_000, PASSES = 8, seed = 12345, xorshift64
(`xs_next`), each value = `xs_mod(r, 1000)`. Checksum: for each pass p,
sum `value ^ p`.

CP3, C++, Rust, Go, Java, and JavaScript store 32-bit elements and use a
64-bit or exact numeric accumulator for this checksum.

Expected stdout (2 lines): `N` then `total`.
Run: `python benchmarks/runner/run_benchmark.py --only sum-array`

## Results

_Updated 2026-12-03T23:53:31 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ sum-array  expected = 4000000
15987891712 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        31.97    29.33   207.5  110.5   1.87x faster     19.5      841
  cpp         35.81    31.48   133.1   66.6   1.67x faster     19.5       49
  go          38.78    33.21   386.3  148.6   1.55x faster     22.2     1750
  cp3         59.94    57.07   251.4   75.3       baseline     69.3      524
  java        117.4    112.9   129.6    4.3   1.96x slower     55.0        1
  js          641.1    615.3   694.9    3.4  10.70x slower     56.2        -
  python     3068.5   3013.9  3182.3    1.7  51.20x slower    159.4        -
    ✓  output verified: 7/7 match oracle '4000000\n15987891712'

gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.67x cpp (36 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.87x rust (32 ms), tripwire 1.20x
gate: BIG WARN (fix this): sum-array: cp3 60 ms is 1.55x go (39 ms), tripwire 1.00x
```
