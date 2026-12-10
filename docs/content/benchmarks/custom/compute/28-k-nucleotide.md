---
title: "k-nucleotide"
description: "A deterministic adaptation of the classic k-nucleotide count: generate one long base sequence once, then for each k in 1, 2, 3, 4 count every k-mer over the alphabet a, c, g, t..."
---
A deterministic adaptation of the classic k-nucleotide count: generate
one long base sequence once, then for each `k` in `1, 2, 3, 4` count
every k-mer over the alphabet `a, c, g, t` and fold the counts, plus the
most-frequent entry, into one running total. Every entry hand-writes the
same counting array indexed by the base-4 code of the k-mer; no entry
uses a standard-library hash map (`HashMap`/`HashSet`/`dict`/`Map`/
builtin `map`/`dictionary`) for the counts. The only containers are
basic arrays/lists.

## Generation (identical in every entry)

```text
LEN  = 200000 bases
code = 0 (a), 1 (c), 2 (g), 3 (t), stored in an i64 array seq[]
stream: xorshift64 seeded with 99991
        (y ^= y << 13; y ^= y >> 7; y ^= y << 17, wrapping u64)
for i in 0..LEN-1:
    r = xs_next(r)
    seq[i] = r % 4
```

There is no stream use after generation; all four phases read the one
`seq[]`.

## Counting rules (identical in every entry)

For each `k` in `[1, 2, 3, 4]`, in that order:

```text
size = 4^k                      (4, 16, 64, 256)
counts = zero-filled array of length size, indexed by base-4 code
for pos in 0..LEN-k:            (straightforward recompute, no rolling update)
    idx = 0
    for t in 0..k-1:
        idx = idx * 4 + seq[pos + t]
    counts[idx] += 1
```

The index is recomputed from scratch for every position in every entry
-- the same loop everywhere, no rolling-index optimisation differences.

Most-frequent scan (before folding): start `maxIdx = 0`, `maxCount = 0`
and scan `idx` in `0..size-1`, updating only on a strict improvement
(`counts[idx] > maxCount`), so ties keep the first index. The four
phases give `(maxIdx, maxCount)` = `(0, 50363)`, `(0, 12774)`,
`(16, 3240)`, `(126, 878)` for `k = 1..4`.

## Folds, in this order

`MOD = 65521`, `total` starting at 0. Per `k`, after counting and the
most-frequent scan:

```text
for idx in 0..size-1:
    total = (total * 31 + (counts[idx] % MOD)) % MOD
total = (total * 31 + maxIdx) % MOD
total = (total * 31 + (maxCount % MOD)) % MOD
```

Output is exactly 2 lines: `LEN`, then `total`.

Expected stdout:

```text
200000
32755
```

Run: `python benchmarks/runner/run_benchmark.py --only k-nucleotide`

## Language notes / deviations

Only the spelling of wrapping `u64` arithmetic and of plain-array
allocation differs; generation, counting, the recompute loop, the
most-frequent scan, folds and output are identical.

- cpp: `uint64_t` arithmetic wraps by definition; `seq`/`counts` are
  `std::vector<std::int64_t>` allocated at exactly `LEN` / `4^k`.
- rust: `wrapping` shifts spell the `u64` wrap (plain `<<`/`>>` on
  `u64`); `seq`/`counts` are `Vec<i64>` (`vec![0; n]`), indexed via
  `usize` casts.
- go: `uint64` arithmetic wraps; `seq`/`counts` are `make([]int64, n)`.
- java: `long` overflow wraps identically and `>>>` is the logical
  shift; stream values are read with `Long.remainderUnsigned(r, 4)` so
  `% 4` is the unsigned remainder of the `u64` stream; `seq`/`counts`
  are `long[]`.
- js: `u64` values are `BigInt`; every left shift in `xs_next` is
  masked with `& ((1n << 64n) - 1n)`. Sequence codes, counts and folds
  (all small) are plain Numbers in plain `Array`s.
- python: plain `int` lists; every stream operation that can overflow
  is masked to 64 bits.
- cp3: `typeSystem: "native"` for exact `u64` (see `package.json`);
  `parseTo<i64>` converts each stream code before storing it in the
  `i64[]` sequence; `counts` is a fresh `i64[]` push-filled with zeros
  per phase.
- goose: flat `i64[>..]` arrays (push-filled, `counts` rebuilt fresh
  per phase); plain `u64` arithmetic wraps in a normal build.

## Results

_Updated 2026-12-09T15:27:29 by `python benchmarks/runner/run_benchmark.py --only k-nucleotide --reps 3`._

```text
  * k-nucleotide  expected = 200000
32755 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  rust        10.73    10.60   261.2  153.6  13.56x faster      5.8      840
  cpp         13.08    11.99   165.3  139.0  11.13x faster      6.2       20
  go          13.09    11.86   454.0  159.7  11.11x faster      3.4     1751
  goose       17.26    12.37   164.0  133.5   8.43x faster      5.9       57
  java        93.14    90.41   110.6   11.2   1.56x faster     39.8        1
  js          109.3    103.4   118.0    6.7   1.33x faster     44.2        -
  cp3         145.5    15.30   165.0   74.9       baseline     10.0      526
  python      273.1    264.4   290.5    4.8   1.88x slower     12.6        -
    +  output verified: 8/8 match oracle '200000\n32755'

gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 11.13x cpp (13 ms), tripwire 1.20x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 13.56x rust (11 ms), tripwire 1.20x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 11.11x go (13 ms), tripwire 1.00x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 1.33x js (109 ms), tripwire 1.00x
gate: BIG WARN (fix this): k-nucleotide: cp3 145 ms is 1.56x java (93 ms), tripwire 1.00x
```
