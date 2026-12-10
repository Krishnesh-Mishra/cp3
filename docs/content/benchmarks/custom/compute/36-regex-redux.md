---
title: "regex-redux"
description: "Deterministic hand-scanned adaptation: generate a code text, count the codes, hand-filter out the ambiguity codes, recount the filtered text, folding every step into one..."
---
Deterministic hand-scanned adaptation: generate a code text, count
the codes, hand-filter out the ambiguity codes, recount the filtered
text, folding every step into one running total `total` starting at
0. No pattern-matching library or engine is used in any entry;
every scan is a plain hand-written loop over an `i64` code array.

Generation: `LEN = 200000` codes from an xorshift64 stream seeded
with 2718 (`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, 64-bit
unsigned), advanced once per draw. At every position the base code
is drawn first, `next % 4`, for the letters a, c, g, t (codes
0..3). At every 1000th position (`pos % 1000 == 999`) a second draw
overrides it with `4 + (next % 4)`, for the ambiguity letters
b, d, h, v (codes 4..7). Codes are stored as an `i64` array
(0..7).

Phase 1 - counts: count each code 0..7 over the text, then fold the
counts in order: `total = (total * 31 + (count % 65521)) % 65521`
per count.

Phase 2 - replacement (filter): build the filtered array keeping
only codes 0..3 (a, c, g, t) and dropping 4..7, the `[^acgt]`
removal done as a hand loop; `replacements` is the number dropped
(200, one per 1000th position). Fold each kept code in order,
`total = (total * 31 + code) % 65521`, then fold `replacements`
the same way.

Phase 3 - recount: recount codes 0..3 over the filtered array and
fold the counts in order as in phase 1.

Constants: `LEN = 200000`, `MOD = 65521`, stream seed `2718`,
override period `1000`.

Rules: generation, counting, filtering and recounting are
hand-written code loops in every entry, identical in stream
consumption and fold order. The standard library is used only for
plain arrays/vectors and IO. No regex or pattern-matching library,
no external packages.

Expected stdout (2 lines): `200000` then `12364`.
Run: `python benchmarks/runner/run_benchmark.py --only regex-redux`

Deviations: only return-plumbing and integer-width plumbing differ
by language. Java holds the unsigned 64-bit stream in a signed
`long`, so it uses the logical right shift and unsigned remainder;
the bit pattern and values are the same. JavaScript keeps the
stream in `BigInt` with an explicit 64-bit mask and stores the
small codes and counts in `Int32Array`. cp3's filtered-length loops
use `usize` indices for the `.length` bound, as in the other cp3
entries; the scan and fold order are unchanged. Goose uses flat
`i64` arrays for the codes, filtered codes and counts, as allowed
for that entry; all operations are otherwise identical.

## Results

_Updated 2026-12-09T15:35:11 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * regex-redux  expected = 200000
12364 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.63    17.42   322.5  147.7  9.29x faster      8.8      840
  goose       17.70    16.80   121.3  115.7  9.25x faster      7.5       57
  go          22.26    20.46   484.4  152.1  7.35x faster     10.4     1752
  cpp         38.91    37.43   128.7   76.5  4.21x faster      5.7       22
  cp3         163.7    33.40   446.4   98.4      baseline     11.6      530
  js          245.7    232.3   274.2    8.5  1.50x slower     46.5        -
  python      284.2    282.4   297.8    2.9  1.74x slower     17.7        -
  java        558.2    93.29  1511.7  100.3  3.41x slower     42.7        1
    +  output verified: 8/8 match oracle '200000\n12364'

gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 4.21x cpp (39 ms), tripwire 1.20x
gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 9.29x rust (18 ms), tripwire 1.20x
gate: BIG WARN (fix this): regex-redux: cp3 164 ms is 7.35x go (22 ms), tripwire 1.00x
```
