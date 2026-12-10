---
title: "fannkuch-redux"
description: "Generate all permutations of [1..N] with N = 11 (11! = 39916800 permutations; N = 12 is too slow for the plain Python entry) by the classic fannkuch-redux count-array rotation..."
---
Generate all permutations of `[1..N]` with `N = 11` (11! = 39916800
permutations; N = 12 is too slow for the plain Python entry) by the
classic fannkuch-redux count-array rotation generation, and count the
pancake flips needed to bring `1` to the front of each permutation.

Every entry uses the same plain structure. `perm` starts as
`[1, 2, ..., N]` and `count` has size `N + 1` with `count[m] = m` for
`m = 1..N` (`count[0]` unused). For each permutation index
`p = 0..N!-1`, in order: copy `perm` to `temp`, then while
`temp[0] != 1` let `k = temp[0]`, reverse the first `k` elements of
`temp`, and count one flip. Track the maximum flip count over all
permutations, and fold each flip count into `total` (starting at 0):
if `p` is even, `total = (total * 31 + flips) % 65521`; if `p` is odd,
`total = ((total * 31 - flips) % 65521 + 65521) % 65521`, the second
modulo normalising the possibly negative dividend in languages whose
`%` truncates toward zero. The next permutation is generated (except
after the last) by walking `m = 2..N`: rotate the first `m` elements
of `perm` left by one, then if `count[m] > 1` decrement `count[m]` and
stop; otherwise reset `count[m] = m` and continue to the larger `m`.
Every visited `m` rotates once per generation step, including the
levels that reset. Permutations are hand-written in every entry; no
library permutation generators are used, and only basic integer
arrays and output are used from each standard library.

Storage widths only: cp3, C++, Rust, Go, Java and Goose hold the
arrays in 64-bit integer arrays, JavaScript in `Int32Array`s and
Python in plain lists of integer values; Goose spells the constants
as literals. CP3 and Goose fill the arrays by pushing (their
dynamic-array initialisation), and Rust casts indices to `usize` for
indexing. There are no other deviations: the generation order, flip
counting and folds are identical everywhere.

Expected stdout (2 lines): `51` then `1648`.
Run: `python benchmarks/runner/run_benchmark.py --only fannkuch-redux`

## Results

_Updated 2026-12-09T15:25:36 by `python benchmarks/runner/run_benchmark.py --only fannkuch-redux --reps 3`._

```text
  * fannkuch-redux  expected = 51
1648 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms   best ms    p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------
  goose      2321.6    2313.5    2466.5   3.6   1.17x faster      4.4       58
  cpp        2449.1    2404.9    2563.2   3.3   1.11x faster      5.1       21
  rust       2548.2    2544.9    2879.6   7.2   1.07x faster      6.8      840
  java       2613.9    2587.2    2860.3   5.6   1.04x faster     39.7        1
  go         2620.9    2608.0    3214.7  12.3   1.04x faster      7.9     1750
  cp3        2720.5    2548.0    2737.9   3.9       baseline      6.3      546
  js         4641.7    4478.2    4878.4   4.3   1.71x slower     38.4        -
  python   160031.7  139469.7  192849.5  16.4  58.82x slower     11.1        -
    +  output verified: 8/8 match oracle '51\n1648'

gate: WARN fannkuch-redux: cp3 2721 ms is 1.11x cpp (2449 ms), watch 1.05x
gate: WARN fannkuch-redux: cp3 2721 ms is 1.07x rust (2548 ms), watch 1.05x
gate: BIG WARN (fix this): fannkuch-redux: cp3 2721 ms is 1.04x go (2621 ms), tripwire 1.00x
gate: BIG WARN (fix this): fannkuch-redux: cp3 2721 ms is 1.04x java (2614 ms), tripwire 1.00x
```
