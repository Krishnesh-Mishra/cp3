---
title: "unicode-upper"
description: "Generate LEN = 200000 codes into an i64 array from xorshift64 seeded with 777777 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17, unsigned 64-bit), taking code = next % 256 for..."
---
Generate `LEN = 200000` codes into an `i64` array from xorshift64 seeded
with `777777` (`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`, unsigned
64-bit), taking `code = next % 256` for each state, so codes are in
`0..255` (the Latin-1 range). Then repeat `PASSES = 4` passes over the
array. Each pass computes the hand-written `upper(c)` mapping below, counts
the codes it changes, and folds into one running `total` (`MOD = 65521`,
starting at `0`, carried across passes):

```text
changed = 0
for c in codes:
    up = upper(c)
    if up != c: changed = changed + 1
    total = (total * 31 + up) % MOD
total = (total * 31 + changed) % MOD
```

No entry calls a library upper-case conversion (`toUpperCase` /
`toUpper` / `to_uppercase`, `str.upper`, or similar) anywhere: the mapping
is the same hand-written `upper()` function in every entry, and the fold
reads only the integer codes. With this seed 43,486 codes change on every
pass (20,276 in `97..122` and 23,210 in `224..254` excluding 247).

## Mapping table

| Code `c` | `upper(c)` | Meaning |
|----------|------------|---------|
| 97..122 | `c - 32` (65..90) | `a`..`z` -> `A`..`Z` |
| 224..246 | `c - 32` (192..214) | `à`..`ö` -> `À`..`Ö` |
| 247 | 247 (unchanged) | `÷` has no upper-case form; excluded explicitly (`c - 32` would wrongly give 215, `×`) |
| 248..254 | `c - 32` (216..222) | `ø`..`þ` -> `Ø`..`Þ` |
| 255 | 255 (unchanged) | `ÿ` -> `Ÿ` adaptation, see Deviations |
| all other codes (0..96, 123..223, 247, 255) | `c` (unchanged) | includes 215 `×` and 223 `ß` |

Expected stdout (2 lines): `200000` then `60754`.
Run: `python benchmarks/runner/run_benchmark.py --only unicode-upper`

## Deviations

- Code-range adaptation (deliberate, identical in every entry): the text
  is a byte-range code array (`0..255`), so full Unicode case mapping does
  not apply. In particular 255 `ÿ` maps to itself here, not to 376 `Ÿ`
  (U+0178), whose code lies outside the array's code range; 223 `ß` is
  likewise unchanged (its full upper-case form is `SS` / U+1E9E). The
  table above is the complete, exact mapping for this benchmark.
- xorshift64 is unsigned 64-bit arithmetic. Java `long` is signed, so its
  entry uses `>>>` for the `>> 7` step and `Long.remainderUnsigned` for
  `% 256`; JavaScript uses masked `BigInt` for the stream (its bitwise
  operators are 32-bit) and converts each code (`0..255`) to a plain
  number; Python masks its left shifts to 64 bits. These spell the same
  unsigned arithmetic in each language's integer model.
- Goose stores the codes in a flat `i64` array (it has no other array
  form needed here); generation, `upper()`, the per-pass fold and the
  output are otherwise identical, with the loop bounds spelled as literals
  as in the other Goose entries.

## Results

_Updated 2026-12-09T15:36:59 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * unicode-upper  expected = 200000
60754 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        18.72    17.18   251.6  140.8  7.94x faster      5.8      839
  goose       19.22    18.02   176.6  128.0  7.74x faster      3.6       57
  cpp         20.02    19.17   136.9  115.4  7.43x faster      6.2       21
  go          20.61    17.53   506.3  155.0  7.22x faster      7.2     1751
  java        91.85    91.11   117.2   14.9  1.62x faster     40.9        1
  js          134.1    131.2   135.1    1.5  1.11x faster     43.4        -
  cp3         148.7    23.50   388.7   99.3      baseline     10.0      524
  python      237.0    234.2   282.6   10.8  1.59x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n60754'

gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.43x cpp (20 ms), tripwire 1.20x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.94x rust (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 7.22x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 1.11x js (134 ms), tripwire 1.00x
gate: BIG WARN (fix this): unicode-upper: cp3 149 ms is 1.62x java (92 ms), tripwire 1.00x
```
