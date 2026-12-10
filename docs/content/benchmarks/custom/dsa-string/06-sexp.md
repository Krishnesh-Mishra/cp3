---
title: "sexp"
description: "Generate 100 s-expr texts depth 4 (seed 12345, xorshift64). Emit text length and FNV-1a hash of concatenated text."
---
Generate 100 s-expr texts depth 4 (seed 12345, xorshift64). Emit text length and FNV-1a hash of concatenated text.

Run: `python benchmarks/runner/run_benchmark.py --only sexp`

## Results

_Updated 2026-12-03T23:52:19 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ sexp  cross-check only (no oracle yet) | sexp | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          11.89    11.03   283.2  217.3  6.09x faster      6.2     1754
  cpp         13.18    10.40   75.45  101.0  5.50x faster      4.7       56
  rust        15.28    11.03   224.2  180.0  4.74x faster      4.7      841
  cp3         72.43    70.88   276.2   70.6      baseline      7.1      532
  java        79.18    71.64   125.7   19.9  1.09x slower     39.8        1
  js          79.97    73.15   115.1   14.6  1.10x slower     44.1        -
  python      110.5    101.4   137.6   11.2  1.53x slower     11.8        -
    ✗  rust output '122590\n6764934848165057546'; expected '56938\n13287444230854067034'

gate: BIG WARN (fix this): sexp: cp3 72 ms is 5.50x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): sexp: cp3 72 ms is 4.74x rust (15 ms), tripwire 1.20x
gate: BIG WARN (fix this): sexp: cp3 72 ms is 6.09x go (12 ms), tripwire 1.00x
```
