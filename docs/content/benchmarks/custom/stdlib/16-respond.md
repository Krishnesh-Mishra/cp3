---
title: "respond"
description: "10000 records, names with one-in-eight quote/backslash escapes, manual JSON render. Emit text length and FNV-1a hash."
---
10000 records, names with one-in-eight quote/backslash escapes, manual JSON render. Emit text length and FNV-1a hash.

Run: `python benchmarks/runner/run_benchmark.py --only respond`

## CP3 status

`cp3/src/index.cp3` is the natural std-only implementation. It uses the
current native/string surface, with no hand-written `if` chains:

| Surface | Status |
| --- | --- |
| Exact 64-bit integer literals | Available with `typeSystem: "rust"` (set in `cp3/package.json`); `1469598103934665603` keeps its exact value |
| `String.fromCharCode(code)` | Available; builds each name byte (`'a' + r % 26`, plus `"`/`\`) |
| Wrapping `u64` multiplication | Checked `*` throws on overflow by design; FNV-1a uses the explicit `u64.wrappingMul(x)` escape hatch |

Already present: `String#charCodeAt` (a byte `number`), string indexing
`s[i]` (also a byte `number`), `parseTo<r_'u64'>` of those bytes, and
`parseTo(value, string)`, which renders a native `u64` exactly and is used
here instead of the number-only `u64.toString()`.

## Results

_Updated 2026-12-03T23:52:44 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ respond  expected = 578079
3348416444655930007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  goose       13.22    12.06   95.57  118.5   7.23x faster      4.4       60
  cpp         14.36    12.02   94.02  113.5   6.66x faster      5.9       53
  go          17.38    12.84   356.7  200.9   5.50x faster     10.3     1756
  rust        17.58    12.96   242.1  179.1   5.44x faster      5.9      842
  java        94.27    90.78   109.7    8.1   1.01x faster     43.8        2
  cp3         95.58    86.45   306.9   61.9       baseline      8.8      546
  js          130.1    120.3   166.1   10.9   1.36x slower     60.1        -
  python     1060.1   1006.7  2093.7   36.8  11.09x slower     13.5        -
    ✓  output verified: 8/8 match oracle '578079\n3348416444655930007'

gate: BIG WARN (fix this): respond: cp3 96 ms is 6.66x cpp (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): respond: cp3 96 ms is 5.44x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): respond: cp3 96 ms is 5.50x go (17 ms), tripwire 1.00x
gate: BIG WARN (fix this): respond: cp3 96 ms is 1.01x java (94 ms), tripwire 1.00x
```
