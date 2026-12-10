---
title: "records"
description: "100k events (Tick/Move/Say/Quit) via xorshift64 seed 12345, 4 passes sum. Emit count, total. Run: python benchmarks/runner/runbenchmark.py --only records"
---
100k events (Tick/Move/Say/Quit) via xorshift64 seed 12345, 4 passes sum. Emit count, total.
Run: `python benchmarks/runner/run_benchmark.py --only records`

## Results

_Updated 2026-12-03T23:51:58 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ records  expected = 100000
17463411840 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  goose       17.22    16.57   106.1  106.1  2.63x faster      7.4       61
  rust        17.75    14.00   262.0  179.1  2.55x faster     11.8      841
  cpp         18.59    16.34   101.0   96.0  2.44x faster      8.8       51
  go          21.91    14.86   328.1  179.5  2.07x faster     11.5     1752
  cp3         45.33    43.28   251.1   94.9      baseline     17.2      542
  java        89.99    82.07   100.4    6.3  1.99x slower     45.2        2
  js          137.3    116.3   149.2    9.3  3.03x slower     69.2        -
  python      242.5    229.0   317.9   10.9  5.35x slower     27.0        -
    ✓  output verified: 8/8 match oracle '100000\n17463411840'

gate: BIG WARN (fix this): records: cp3 45 ms is 2.44x cpp (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): records: cp3 45 ms is 2.55x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): records: cp3 45 ms is 2.07x go (22 ms), tripwire 1.00x
```
