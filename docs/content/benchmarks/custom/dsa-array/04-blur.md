---
title: "blur"
description: "W=256, PASSES=16, image WxW random bytes seed 12345, ping-pong blur. Emit W, total."
---
W=256, PASSES=16, image WxW random bytes seed 12345, ping-pong blur. Emit W, total.

Run: `python benchmarks/runner/run_benchmark.py --only blur`

## Results

_Updated 2026-12-03T23:51:00 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ blur  expected = 256
7734030 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust        12.83    11.90   188.1  176.7   1.68x faster      4.7      843
  cpp         19.29    14.83   100.6   99.7   1.12x faster      4.4       53
  go          21.48    13.47   377.0  200.7   1.00x faster      6.0     1750
  cp3         21.52    18.67   207.2  129.3       baseline      8.6      525
  js          92.31    82.02   149.7   20.5   4.29x slower     41.0        -
  java        115.4    106.3   156.3   13.7   5.36x slower     38.8        1
  python      512.2    500.8   533.1    1.8  23.81x slower     12.2        -
    ✓  output verified: 7/7 match oracle '256\n7734030'

gate: WARN blur: cp3 22 ms is 1.12x cpp (19 ms), watch 1.05x
gate: BIG WARN (fix this): blur: cp3 22 ms is 1.68x rust (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): blur: cp3 22 ms is 1.00x go (21 ms), tripwire 1.00x
```
