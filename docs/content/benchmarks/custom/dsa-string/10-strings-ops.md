---
title: "strings-ops"
description: "Generate a text of WORDS = 20000 words, then run four phases over it: split, join, indexOf, replace. Every entry outputs exactly 2 lines: the split part count, then the folded..."
---
Generate a text of `WORDS = 20000` words, then run four phases over it:
split, join, indexOf, replace. Every entry outputs exactly 2 lines:
the split part count, then the folded total.

## Representation (uniform, all 8 entries)

The text is an **i64 code array** - one integer code per character - never
a materialised string. It is built word by word in `build()`: a single
space code `32` between words (none before the first), each word length
drawn first as `3 + next % 8` (3..10), then that many letters
`97 + next % 26` (`'a'` + `next % 26`), where `next` is xorshift64
(`x ^= x << 13; x ^= x >> 7; x ^= x << 17`, modulo 2^64) seeded with
`12345`. Only the RNG state is u64 (BigInt masked to 64 bits in
JavaScript); the codes, indices and total are plain integers everywhere.

Split, join, indexOf and replace are **hand-written loops over the code
arrays, identical in every entry**. No library split/join/replace/indexOf
is used as the measured mechanism anywhere (comments aside, there is not
one such call), and no string is built at any point - push/length/index
on the code arrays are the only array primitives used. Stdlib basic only,
no external packages.

## Phases and exact fold sequence

`total` starts at 0; every fold step is `total = (total * 31 + value) % 65521`,
applied in exactly this order:

1. **split** (on space code 32): hand scan; parts are the maximal runs
   between spaces (single spaces, so no empty parts). Record each part's
   start and length, and per part in order fold: part length, first code,
   last code.
2. **join**: hand copy of the recorded parts into a new code array with
   `'-'` code 45 between parts. Fold the joined length, then every code
   of the joined array in order.
3. **indexOf** (on the **original** text array, before replace): hand
   search for pattern codes `[116, 104, 101]` (`"the"`), counting
   overlapping occurrences. Fold the first index (`-1` folds as `0`),
   then the occurrence count. (On the replaced array the pattern would
   be absent, since `101` is rewritten in phase 4 - hence original.)
4. **replace**: hand rewrite of every code `101` (`'e'`) to `69` (`'E'`)
   in the joined array **in place**, counting replacements. Fold the
   replacement count, then roll every code of the replaced array into
   the total in order.

Sanity intermediates for this seed/size: text and joined length 149278,
first `"the"` index 48197, overlapping occurrences 3, replacements 4831.

## Expected stdout (2 lines)

```
20000
29925
```

Run: `python benchmarks/runner/run_benchmark.py --only strings-ops`

## Deviations

None. All 8 entries (cp3, C++, Rust, Go, Java, JavaScript, Python, Goose)
use the identical construction, hand loops, phase order and fold sequence
above, and all produce the expected output. Language-level spellings only:
Goose inlines the constants as literals (house style for that entry form),
JavaScript keeps the RNG in masked BigInt while codes stay plain numbers,
and Java stores codes in an `ArrayList<Long>` (its stdlib code array).

## Results

_Updated 2026-12-09T15:35:26 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * strings-ops  expected = 20000
29925 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       14.61    14.38   100.3  114.9  10.05x faster      6.6       58
  rust        18.76    16.56   303.9  146.2   7.83x faster      3.5      842
  go          25.24    22.59   351.8  142.1   5.82x faster     14.5     1752
  cpp         74.72    71.71   179.1   56.4   1.97x faster      9.2       23
  js          120.9    119.4   135.1    6.9   1.21x faster     53.5        -
  java        129.4    107.8   140.7   13.2   1.13x faster     45.0        2
  python      143.9    143.8   176.0   12.0   1.02x faster     16.6        -
  cp3         146.8    25.25   192.8   71.2       baseline     12.3      529
    +  output verified: 8/8 match oracle '20000\n29925'

gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.97x cpp (75 ms), tripwire 1.20x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 7.83x rust (19 ms), tripwire 1.20x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 5.82x go (25 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.21x js (121 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.02x python (144 ms), tripwire 1.00x
gate: BIG WARN (fix this): strings-ops: cp3 147 ms is 1.13x java (129 ms), tripwire 1.00x
```
