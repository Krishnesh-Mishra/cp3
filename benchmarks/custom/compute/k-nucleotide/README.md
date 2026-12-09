# k-nucleotide - counting k-mers in base-4 order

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
