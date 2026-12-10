---
title: "parse-numbers"
description: "Generate 200,000 number strings as code arrays (char codes, not host strings) from a xorshift64 stream seeded with 1357 (y ^= y << 13; y ^= y >> 7; y ^= y << 17, three draws..."
---
Generate 200,000 number strings as code arrays (char codes, not host
strings) from a xorshift64 stream seeded with 1357
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, three draws per entry in
order): sign draw `next % 4` (negative iff 0), integer-part draw
`next % 100000` (0..99999, decimal digits with no leading zeros except
the value 0 itself, which is `"0"`), fraction draw `next % 1000`
(exactly three fractional digits, zero-padded). The form is optional
`-` (45), integer digits, `.` (46), three fraction digits; all entries
are stored before anything is measured.

Then, per entry in generation order (interleaved, one entry fully
before the next), fold three hand-written results into the running
total modulo 65521:

1. `parseIntHand`: signed integer part only, stopping at `.`; fold
   `total = (total * 31 + ((v % 65521) + 65521) % 65521) % 65521`.
2. `parseThousandthsHand`: integer thousandths
   `sign * (intPart * 1000 + frac)` (e.g. `007` contributes 7); same fold.
3. `formatBack`: format that thousandths value back to codes by
   hand divmod - `-` iff the value is negative, integer digits via a
   reversed buffer, `.`, three zero-padded fraction digits - and fold
   every produced code the same way.

All parsing and number-to-string work is hand-written over the code
arrays in every entry: digits are accumulated by `v * 10 + (code - 48)`
and produced by `% 10` / `/ 10` divmod into a reversed buffer. No
library string-to-number or number-to-string conversion (no
`parseInt`/`parseFloat`, `strconv`, `toString`, `std::to_string`, ...)
is used for generation, parsing or formatting, and decimals are never
parsed as floats - integer thousandths keep every entry exact. The
only conversions of built-in values are the house narrowing of RNG
draws (JavaScript `Number(...)` on `BigInt` draws, cp3
`parseTo<i64>(...)` on `u64` draws, Goose `as i64`, Java
`Long.remainderUnsigned` on the signed-long bit pattern of the u64
state); final printing of the two output lines is outside the measure.

Expected stdout (2 lines): `200000` then `61894`.
Run: `python benchmarks/runner/run_benchmark.py --only parse-numbers`

Deviations: Goose stores all codes in one flat array with a start
offset and length per entry (it has no nested dynamic code arrays in
this shape) and passes each entry to the same hand functions as a
slice; the algorithms are otherwise identical.

## Results

_Updated 2026-12-09T15:36:02 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * parse-numbers  expected = 200000
61894 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        45.51    41.30   334.8  119.7  5.22x faster     18.0      843
  goose       57.20    56.13   153.2   62.8  4.15x faster     21.9       59
  cpp         104.0    85.10   198.7   47.1  2.28x faster     18.5       25
  java        140.3    139.0   176.7   14.0  1.69x faster     72.4        2
  go          145.7    63.95   695.9  113.9  1.63x faster     21.4     1754
  cp3         237.5    101.5   280.9   45.3      baseline     51.5      530
  js          303.0    301.2   331.2    5.4  1.28x slower    146.8        -
  python     1142.4   1135.8  1266.0    6.2  4.81x slower     48.8        -
    +  output verified: 8/8 match oracle '200000\n61894'

gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 2.28x cpp (104 ms), tripwire 1.20x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 5.22x rust (46 ms), tripwire 1.20x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 1.63x go (146 ms), tripwire 1.00x
gate: BIG WARN (fix this): parse-numbers: cp3 238 ms is 1.69x java (140 ms), tripwire 1.00x
```
