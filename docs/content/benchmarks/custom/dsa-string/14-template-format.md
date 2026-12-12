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

_Updated 2026-12-12T19:43:40 by `python benchmarks/runner/run_benchmark.py --only template-format --reps 5`._

```text
  * template-format  expected = 20000
28308 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        18.51    18.18   30.98   26.3   1.40x faster      4.7      844
  go          19.42    19.19   31.30   24.0   1.33x faster      6.0     1756
  goose       19.79    19.48   33.54   27.6   1.31x faster      4.4       61
  cpp         23.01    21.60   32.04   17.9   1.12x faster      4.2       24
  cp3         25.88    25.06   242.9  112.0       baseline      6.7      539
  js          115.4    113.2   129.3    5.6   4.46x slower     63.3        -
  java        138.4    124.8   155.0    8.5   5.35x slower     52.8        3
  python      444.0    429.4   495.7    5.6  17.15x slower     11.7        -
    +  output verified: 8/8 match oracle '20000\n28308'

gate: WARN template-format: cp3 26 ms is 1.12x cpp (23 ms), watch 1.05x
gate: BIG WARN (fix this): template-format: cp3 26 ms is 1.40x rust (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): template-format: cp3 26 ms is 1.33x go (19 ms), tripwire 1.00x
```
