---
title: "template-format"
description: "Generate RECORDS = 20000 records sequentially (record i in 0..19999) from one xorshift64 stream seeded with 13579 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17). Per record,..."
---
Generate `RECORDS = 20000` records sequentially (record `i` in
`0..19999`) from one xorshift64 stream seeded with `13579`
(`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`). Per record, draws are
made in this order: `name` is 5 codes `97 + (next % 26)`; `score` is
`next % 100000`; `ratioThousandths` is `next % 100000` (the value
`ratioThousandths / 1000`, integer part `0..99`); `ok` is
`(next % 2) == 0`; then `items[3]` is three values `next % 1000`,
`next % 1000`, `next % 1000`.

Every entry uses the same template, as an integer code array (single
spaces, no trailing space):

`user={name} score={score} ratio={ratio} ok={ok} items={items}`

The formatter is hand-written identically everywhere: build an empty
output code array `out`, scan the template codes copying literals, and
on `{` (123) scan to `}` (125), collecting the placeholder name codes
between them. The name codes are hand-compared, in that order, to the
known key code arrays `name`, `score`, `ratio`, `ok`, `items`, and the
matching value is appended by hand:

- `name`: its 5 codes as-is.
- `score`: decimal digits by hand divmod through a reversed buffer, no
  leading zeros except `0` itself.
- `ratio`: integer part `ratioThousandths / 1000` in decimal, then `.`
  (46), then exactly three fractional digits zero-padded from
  `ratioThousandths % 1000` (`48 + frac / 100`, `48 + (frac / 10) % 10`,
  `48 + frac % 10`).
- `ok`: `true` (116, 114, 117, 101) if ok, else `false`
  (102, 97, 108, 115, 101).
- `items`: `[` (91), decimal `items[0]`, `, ` (44, 32), decimal
  `items[1]`, `, ` (44, 32), decimal `items[2]`, `]` (93).

No library string substitution or format function is used anywhere;
only basic arrays and I/O. After formatting each record, fold
`out.length` first, then every `out` code in order, into the running
total: `total = (total * 31 + code) % 65521`.

Constants: `RECORDS = 20000`, `SEED = 13579`, `MOD = 65521`.

Unavoidable syntax/ownership differences only: Java keeps the u64
stream in a signed `long` with `>>>`/`remainderUnsigned`, JavaScript
keeps it in `BigInt` with masking, and Goose (which has no string type
involved here) uses flat `i64` arrays and passes them as slices.

Expected stdout (2 lines): `20000` then `28308`.
Run: `python benchmarks/runner/run_benchmark.py --only template-format`

## Results

_Updated 2026-12-09T15:37:13 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * template-format  expected = 20000
28308 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cpp         21.90    20.91   135.6  110.9  7.16x faster      4.7       24
  goose       22.64    22.28   163.3  117.1  6.93x faster      3.8       61
  go          24.75    23.48   619.8  154.4  6.34x faster      6.0     1756
  rust        24.97    22.89   304.0  137.9  6.28x faster      4.8      844
  java        127.3    126.6   185.7   23.2  1.23x faster     55.8        3
  js          132.8    126.4   134.7    3.3  1.18x faster     43.3        -
  cp3         156.8    53.41   201.4   55.3      baseline      6.1      536
  python      431.8    428.3   456.3    3.5  2.75x slower     11.7        -
    +  output verified: 8/8 match oracle '20000\n28308'

gate: BIG WARN (fix this): template-format: cp3 157 ms is 7.16x cpp (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 6.28x rust (25 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 6.34x go (25 ms), tripwire 1.00x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 1.18x js (133 ms), tripwire 1.00x
gate: BIG WARN (fix this): template-format: cp3 157 ms is 1.23x java (127 ms), tripwire 1.00x
```
