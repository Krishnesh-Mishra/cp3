---
title: "sort-comparator"
description: "Generate N = 200000 i32 keys from xorshift64 seeded with 12345 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17), taking key = next % 1000000 for each state, into a plain array...."
---
Generate `N = 200000` `i32` keys from xorshift64 seeded with `12345`
(`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`), taking
`key = next % 1000000` for each state, into a plain array. The array is
regenerated identically for the second phase.

Sorting is a hand-written recursive mergesort with one temp buffer per
sort: `sortWithComparator(arr, cmp)` allocates the temp and calls the
recursive range sort over the half-open range `[lo, hi)` with
`mid = (lo + hi) / 2`, sorting `[lo, mid)` then `[mid, hi)`, then merging.
The merge takes the left element exactly when the comparator callback
`cmp(a, b)` ("`a` before `b`") returns true for the two heads, copies any
remainder, and copies the merged range back. Element comparisons in the
merge go only through `cmp` - there is no direct `<`/`>` on elements in
the merge loop in any entry. No library sort is used anywhere; arrays are
only storage.

Phase 1 sorts ascending with `cmp = (a, b) => a < b` and folds
`total = (total * 31 + sorted[i]) % 65521` over the sorted array starting
from `total = 0`. Phase 2 regenerates the same keys, sorts descending
with `cmp = (a, b) => a > b`, and folds into the same `total`. The full
`N = 200000` is used in every entry, including Python.

Expected stdout (2 lines): `200000` then `54705`.
Run: `python benchmarks/runner/run_benchmark.py --only sort-comparator`

Unavoidable deviations:

- Goose has no storable function values (a function-value parameter type
  is rejected as compile-time-only), so it cannot pass a closure through
  the recursion. It instead uses a named `fn cmp(a, b) -> bool` with the
  same signature, called for every merge comparison; a global
  `descending` flag selects `a < b` vs `a > b` inside `cmp`. Generation,
  recursion, merge loops and folds are otherwise identical.
- xorshift64 is unsigned 64-bit arithmetic. Java `long` is signed, so its
  entry uses `>>>` for the `>> 7` step and `Long.remainderUnsigned` for
  `% 1000000`; JavaScript uses masked `BigInt` (its bitwise operators are
  32-bit) and Python masks its left shifts to 64 bits. These spell the
  same unsigned arithmetic in each language's integer model.

## Results

_Updated 2026-12-09T14:39:56 by `python benchmarks/runner/run_benchmark.py --only sort-comparator --reps 3`._

```text
  * sort-comparator  expected = 200000
54705 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        57.06    54.80   401.5  116.6  5.43x faster      6.2      841
  cpp         61.03    56.51   223.7   83.7  5.08x faster      6.2       23
  goose       64.77    63.41   183.6   66.4  4.79x faster      6.0       58
  go          93.35    72.76   776.7  127.5  3.32x faster      8.9     1752
  java        218.1    213.2   268.9   13.2  1.42x faster     46.6        2
  js          238.8    219.7   256.0    7.6  1.30x faster     42.4        -
  cp3         310.0    147.6   336.1   38.6      baseline      9.0      529
  python     1475.6   1450.6  1544.3    3.3  4.76x slower     26.5        -
    +  output verified: 8/8 match oracle '200000\n54705'

gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 5.08x cpp (61 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 5.43x rust (57 ms), tripwire 1.20x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 3.32x go (93 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 1.30x js (239 ms), tripwire 1.00x
gate: BIG WARN (fix this): sort-comparator: cp3 310 ms is 1.42x java (218 ms), tripwire 1.00x
```
