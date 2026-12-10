---
title: "string-builder"
description: "Generate pieces from an xorshift64 stream seeded with 2468 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17). Each piece is 6 codes drawn in order: a letter code 97 + (next %..."
---
Generate pieces from an xorshift64 stream seeded with `2468`
(`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`). Each piece is 6
codes drawn in order: a letter code `97 + (next % 26)`, then five
digit codes `48 + (next % 10)`.

Phase 1 appends `PIECES = 100000` pieces to a hand-written `Builder`
holding one growable code array `buf`: `appendPiece` stores the
piece's codes one by one through `appendCode`, and `toCodes` returns
the array itself. Every 10000 pieces (`SNAP_EVERY`) the snapshot
`toCodes()` is folded into the running total,
`total = (total * 31 + (len % 65521)) % 65521`, followed by a rolling
fold `h = (h * 31 + code) % 65521` over only the last 16 codes of the
snapshot (`buf[len-16..len]`), itself folded the same way. After the
last piece the full length (600000) and a rolling fold over all
600000 codes are folded the same way.

Phase 2 repeats the naive string-concatenation cost: starting from
an empty code array, the same stream is regenerated from seed 2468
and its first `CONCAT_PIECES = 1000` pieces are appended by hand
copying the whole accumulated array plus the new piece into a fresh
array at every step (the quadratic copy loop is written out in every
entry). The final length and a rolling fold over all 6000 codes are
folded into the same total.

Every entry uses the same `Builder { buf }` object with
`appendCode` / `appendPiece` / `toCodes`, storing integer codes in a
growable array; no entry uses its language's string builder, string
concatenation or `join` as the mechanism. Unavoidable
syntax/ownership differences only: Goose has no classes or methods,
so its `Builder` is a plain struct mutated by free functions taking
`Builder&`, `toCodes` returns a slice view of `buf`, and the concat
step assigns `copy(t)` because a resizable value cannot be moved
implicitly; Java uses `>>>`/`remainderUnsigned` and JavaScript
`BigInt` masking for the unsigned 64-bit stream. The concat count is
1000 pieces (about 3M hand copies) rather than more so the Python
entry finishes in about a second; the quadratic copying itself is
identical everywhere.

Constants: `SEED = 2468`, `PIECES = 100000`, `SNAP_EVERY = 10000`,
`CONCAT_PIECES = 1000`, `MOD = 65521`.

Expected stdout (2 lines): `600000` then `26015`.
Run: `python benchmarks/runner/run_benchmark.py --only string-builder`

## Results

_Updated 2026-12-09T15:35:43 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * string-builder  expected = 600000
26015 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        34.59    30.51   294.1  126.1  4.91x faster     13.3      843
  goose       35.38    33.49   184.6  102.6  4.80x faster      9.0       58
  go          47.81    47.05   571.5  136.2  3.55x faster     23.4     1754
  cpp         96.19    94.09   151.3   28.5  1.76x faster     13.7       24
  cp3         169.7    32.35   172.3   64.2      baseline     19.3      536
  java        176.1    159.5   176.8    5.7  1.04x slower     86.8        2
  js          194.9    187.3   216.9    7.7  1.15x slower     86.3        -
  python      450.7    424.9   452.4    3.5  2.66x slower     21.2        -
    +  output verified: 8/8 match oracle '600000\n26015'

gate: BIG WARN (fix this): string-builder: cp3 170 ms is 1.76x cpp (96 ms), tripwire 1.20x
gate: BIG WARN (fix this): string-builder: cp3 170 ms is 4.91x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): string-builder: cp3 170 ms is 3.55x go (48 ms), tripwire 1.00x
```
