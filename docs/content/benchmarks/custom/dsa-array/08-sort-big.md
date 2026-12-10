---
title: "sort-big"
description: "One xorshift64 stream seeded with 12345 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17) feeds all three phases in order; the stream is not reseeded between phases. Each phase..."
---
One xorshift64 stream seeded with 12345 (`y = x; y ^= y << 13; y ^= y >> 7;
y ^= y << 17`) feeds all three phases in order; the stream is not reseeded
between phases. Each phase generates a fresh collection and folds its sorted
result into the one running total (starting at 0, modulo 65521 at every step):

- Phase 1 (ints): `INT_N = 1000000` values `next % 1000000`, sorted ascending;
  fold `total = (total * 31 + (v % 65521)) % 65521` over the sorted values.
- Phase 2 (strings): `STRING_N = 100000` strings of length 8, each code
  `next % 26` mapped to `'a' + code`, sorted ascending by `compareStr`;
  fold `total = (total * 31 + code) % 65521` over every char code (the ASCII
  code of the character, so `'a'` is 97) of every string in sorted order.
- Phase 3 (objects): `OBJECT_N = 200000` objects `{key: i64, tag: i64}` with
  `key = next % 100000` and `tag` the creation index, stably sorted by `key`
  only; fold `total = (total * 31 + (tag % 65521)) % 65521` over the sorted
  order (this verifies stability, since equal keys keep creation order).

`compareStr(a, b)` is the same explicit loop in every entry: compare char
codes over the shorter length, return -1/1 on the first difference, and on a
shared prefix the shorter string is less.

Every entry hand-writes the identical iterative bottom-up mergesort (chosen
over the recursive split so the Python entry stays feasible without reducing
any phase size): `width = 1, 2, 4, ...`; for each `lo` stepping by
`2 * width`, merge `a[lo:mid]` and `a[mid:hi]` (with `mid`/`hi` clamped to the
array length) into the single auxiliary buffer of the same length, taking the
left element on `<=` (value for ints, `compareStr(...) <= 0` for strings,
`.key` for objects), then copy `aux[lo:hi]` back into `a[lo:hi]`. No library
sort is called in any entry; the standard library is used only for basic
containers and output.

Unavoidable syntax/storage differences only: cp3 uses typed `i32[]`/`string[]`/
`Item[]` arrays with push-built aux buffers and `charCodeAt` in `compareStr`;
Java uses `>>>`/`remainderUnsigned` and JavaScript `BigInt` masking for the
unsigned 64-bit stream; Rust clones `String` elements through the aux buffer.
Goose strings are `const u8[:]` slices into one flat `u8` pool appended in
stream order (each string is an 8-byte row slice), because Goose forbids
resizable array elements and slices rooted at a local; its objects are plain
`Item` structs in an array, copied through the aux buffer like the other
entries. The algorithm, fields and folds are otherwise identical.

Constants: `INT_N = 1000000`, `STRING_N = 100000`, `OBJECT_N = 200000`,
`STRING_LEN = 8`, `MOD = 65521`. Expected stdout (2 lines): `1000000` then
`22110`. Run: `python benchmarks/runner/run_benchmark.py --only sort-big`

## Results

_Updated 2026-12-09T15:12:36 by `python benchmarks/runner/run_benchmark.py --only sort-big --reps 3`._

```text
  * sort-big  expected = 1000000
22110 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       188.5    187.0   346.0  38.0   4.33x faster     22.2       60
  cpp         202.2    189.5   373.2  40.2   4.04x faster     24.5       26
  go          237.8    228.6   894.7  84.2   3.44x faster     18.8     1754
  rust        345.9    333.6   672.3  42.6   2.36x faster     20.0      846
  java        431.8    411.8   462.2   5.8   1.89x faster     73.9        3
  js          696.6    682.2   698.2   1.3   1.17x faster     75.9        -
  cp3         816.9    697.2   864.2  10.9       baseline     51.4      562
  python     9740.0   9385.2  9797.9   2.3  11.92x slower    109.7        -
    +  output verified: 8/8 match oracle '1000000\n22110'

gate: BIG WARN (fix this): sort-big: cp3 817 ms is 4.04x cpp (202 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 2.36x rust (346 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 3.44x go (238 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 1.17x js (697 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-big: cp3 817 ms is 1.89x java (432 ms), tripwire 1.00x
```
