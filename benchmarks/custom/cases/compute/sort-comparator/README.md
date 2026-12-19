# sort-comparator - comparator-closure mergesort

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only sort-comparator`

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
