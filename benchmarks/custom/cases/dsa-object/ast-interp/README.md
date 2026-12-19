# ast-interp - generated arithmetic AST, recursive eval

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only ast-interp`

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
