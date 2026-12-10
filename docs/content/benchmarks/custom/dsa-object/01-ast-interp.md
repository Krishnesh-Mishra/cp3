---
title: "ast-interp"
description: "Build an arithmetic AST by recursive build(depth) from a xorshift64 stream, count its nodes, then evaluate the whole tree 2000 times folding each result into a running total...."
---
Build an arithmetic AST by recursive `build(depth)` from a xorshift64
stream, count its nodes, then evaluate the whole tree 2000 times folding
each result into a running total. Constants: `DEPTH = 10`,
`REPEATS = 2000`, `MOD = 65521`, RNG seed `99991`. The RNG state is a
u64; each `build` call draws the next value in preorder (before its
children) with `y ^= y << 13; y ^= y >> 7; y ^= y << 17`, and increments
the global created-node counter once per node.

A node is `{kind, value, left, right}` with children injected by the
constructor. Kinds: `0` const (`value` is the constant, no children),
`1` neg, `2` add, `3` mul, `4` sub. At depth 0 a node is a const with
`value = (r % 100) - 50`. At depth > 0, `kind = 1 + (r % 4)` and
`value = 0`: neg builds only its left child (`right` is null), while
add/mul/sub build left then right. Because neg nodes have one child the
depth-10 tree holds 742 nodes (312 const, 119 neg, 100 add, 103 mul,
108 sub), not a full 2047.

`countNodes(null) = 0`, else `1 + countNodes(left) + countNodes(right)`.
`foldEval(v) = ((v % MOD) + MOD) % MOD` is defined first; `eval` returns
`foldEval(value)` for a const, `foldEval(-eval(left))` for neg, and
`foldEval(eval(left) op eval(right))` for add/mul/sub. Build once,
print `countNodes(root)` (the same 742 the global counter reaches),
then repeat `total = (total * 31 + foldEval(eval(root))) % MOD`
2000 times and print `total`.

Expected stdout (2 lines): `742` then `35079`.
Run: `python benchmarks/runner/run_benchmark.py --only ast-interp`

Unavoidable deviations: eval normalizes with `foldEval` at every node
instead of carrying the raw mathematical value, because that value
needs 120 bits -- past i64, where cp3's checked arithmetic traps and
JavaScript's Number would round. Keeping every result in `[0, MOD)`
bounds each product below `MOD^2`, and since `+`, `-`, `*` and negation
preserve residues mod MOD, `foldEval(eval(root))` and the final total
are exactly the unbounded model's. Goose has no reference type, so its
nodes live in a pool array linked by index (`-1` is null) and are pushed
after their children are built; the preorder draw order is unchanged.
JavaScript keeps the u64 RNG state in a BigInt (kinds, values and totals
are Numbers, exact at these magnitudes) and Java keeps the u64 state in
a signed long's bits, using `>>>` and `Long.remainderUnsigned`.

## Results

_Updated 2026-12-09T15:02:10 by `python benchmarks/runner/run_benchmark.py --only ast-interp --reps 3`._

```text
  * ast-interp  expected = 742
35079 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        28.05    26.16   307.6  134.3  6.25x faster      4.2      840
  cpp         33.27    21.45   154.3  105.5  5.27x faster      4.7       23
  goose       34.20    27.42   195.5  111.0  5.13x faster      4.4       58
  go          41.75    36.99   647.1  145.0  4.20x faster      5.7     1754
  java        87.45    72.36   103.1   17.5  2.01x faster     39.1        2
  js          117.3    90.37   150.7   25.3  1.50x faster     40.3        -
  cp3         175.4    29.62   204.7   68.7      baseline      6.1      518
  python      267.2    256.6   267.7    2.4  1.52x slower     11.2        -
    +  output verified: 8/8 match oracle '742\n35079'

gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 5.27x cpp (33 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 6.25x rust (28 ms), tripwire 1.20x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 4.20x go (42 ms), tripwire 1.00x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 1.50x js (117 ms), tripwire 1.00x
gate: BIG WARN (fix this): ast-interp: cp3 175 ms is 2.01x java (87 ms), tripwire 1.00x
```
