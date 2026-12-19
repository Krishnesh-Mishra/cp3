# strings-ops - hand split / join / indexOf / replace over code arrays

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

Run: `python benchmarks/custom/runner/run_benchmark.py --only strings-ops`

## Deviations

None. All 8 entries (cp3, C++, Rust, Go, Java, JavaScript, Python, Goose)
use the identical construction, hand loops, phase order and fold sequence
above, and all produce the expected output. Language-level spellings only:
Goose inlines the constants as literals (house style for that entry form),
JavaScript keeps the RNG in masked BigInt while codes stay plain numbers,
and Java stores codes in an `ArrayList<Long>` (its stdlib code array).
