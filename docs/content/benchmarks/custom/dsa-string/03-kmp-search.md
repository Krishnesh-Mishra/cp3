---
title: "kmp-search"
description: "Generate a text of LEN = 500000 codes 0..3 (written a..d) from an xorshift64 stream seeded with 86420 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17), taking each code as the..."
---
Generate a text of `LEN = 500000` codes 0..3 (written `a`..`d`) from an
xorshift64 stream seeded with `86420` (`y = x; y ^= y << 13; y ^= y >> 7;
y ^= y << 17`), taking each code as the next stream value mod 4. Then draw
the pattern from the same, continuing stream (no reseed): `PATLEN = 16`
codes, each the next stream value mod 4. Plant the pattern into the text
by overwriting, at positions `1000`, `100000`, `250000` and `499000`,
the 16 text codes starting there with the pattern codes, so at least
those four occurrences exist (a random length-16 pattern over a 4-code
alphabet would otherwise almost surely occur nowhere).

Every entry uses the same hand-written KMP, with no library search,
`indexOf`/`find`-style substring search or KMP anywhere. First the prefix
function `pi[]` for the pattern: `pi[0] = 0`, `k = 0`, and for `i` in
`1..PATLEN-1`: while `k > 0` and `pattern[k] != pattern[i]`, set
`k = pi[k-1]`; if `pattern[k] == pattern[i]`, increment `k`; then
`pi[i] = k`. The `pi` values are folded into the running total first, one
by one: `total = (total * 31 + pi[i]) % 65521`. Then a single scan of the
text: `j = 0` (matched length); for `i` in `0..LEN-1`: while `j > 0` and
`text[i] != pattern[j]`, set `j = pi[j-1]`; if `text[i] == pattern[j]`,
increment `j`; if `j == PATLEN`, record a match at `i - PATLEN + 1`:
`count += 1`, `total = (total * 31 + ((i - PATLEN + 1) % 65521)) % 65521`,
and `j = pi[j-1]` so overlapping occurrences are counted. After the scan
the count is folded the same way: `total = (total * 31 + count) % 65521`.

The text, pattern and `pi` are plain integer-code arrays in every entry
(codes 0..3, never character strings) and the generation, planting,
prefix function, scan and folds are step-for-step identical. Unavoidable
differences only: Java keeps the stream in a signed `long` bit pattern
(`>>>` shift and `Long.remainderUnsigned`), JavaScript and Python mask
the stream explicitly to 64 bits (`BigInt` in JavaScript), and Goose
holds its flat `i64` arrays as push-built lists, including the four plant
positions.

Constants: `LEN = 500000`, `PATLEN = 16`, `MOD = 65521`, seed `86420`.

Expected stdout (2 lines): `4` then `48080`.
Run: `python benchmarks/runner/run_benchmark.py --only kmp-search`

## Results

_Updated 2026-12-09T15:36:32 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * kmp-search  expected = 4
48080 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       17.61    16.29   166.7  129.3  6.56x faster      3.6       58
  cpp         19.05    17.33   146.3  121.5  6.07x faster      6.1       22
  go          20.53    15.69   642.6  159.3  5.63x faster      3.4     1752
  rust        20.54    18.07   245.3  137.9  5.63x faster      3.5      841
  java        103.6    87.72   109.1   11.1  1.12x faster     41.4        1
  cp3         115.6    22.94   153.4   69.0      baseline     14.4      532
  js          149.7    140.6   157.3    5.6  1.30x slower     41.3        -
  python      267.9    266.0   311.8    9.2  2.32x slower     20.5        -
    +  output verified: 8/8 match oracle '4\n48080'

gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 6.07x cpp (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 5.63x rust (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 5.63x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): kmp-search: cp3 116 ms is 1.12x java (104 ms), tripwire 1.00x
```
