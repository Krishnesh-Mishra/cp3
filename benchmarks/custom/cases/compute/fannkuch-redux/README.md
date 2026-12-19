# fannkuch-redux - permutation flip counts (Pfannkuch)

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only fannkuch-redux`
