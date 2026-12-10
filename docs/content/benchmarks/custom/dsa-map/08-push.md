---
title: "push"
description: "Vector growth, marks as indices (pointer stability). N=1000000, key=xsmod(r,1000000), val=i%97, mark every 64. Emit nitems, nmarks, total(keys), mt(vals)."
---
Vector growth, marks as indices (pointer stability). N=1_000_000, key=xs_mod(r,1000000), val=i%97, mark every 64. Emit nitems, nmarks, total(keys), mt(vals).

Run: `python benchmarks/runner/run_benchmark.py --only push`

## Results

_Updated 2026-12-03T23:51:45 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ push  expected = 1000000
15625
499758894813
750050 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         20.09    19.23   104.5   92.9   1.34x faster     12.3       49
  rust        22.41    18.17   234.7  154.3   1.20x faster     21.2      840
  go          26.70    16.48   378.7  181.9   1.01x faster     22.7     1752
  cp3         26.97    25.70   261.6  127.9       baseline     33.5      543
  java        105.0    102.5   120.2    5.9   3.89x slower     80.7        1
  js          396.4    352.2   431.6    5.7  14.70x slower    301.3        -
  python      729.6    710.1   760.0    2.0  27.05x slower    112.9        -
    ✓  output verified: 7/7 match oracle '1000000\n15625\n499758894813\n750050'

gate: BIG WARN (fix this): push: cp3 27 ms is 1.34x cpp (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): push: cp3 27 ms is 1.20x rust (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): push: cp3 27 ms is 1.01x go (27 ms), tripwire 1.00x
```
