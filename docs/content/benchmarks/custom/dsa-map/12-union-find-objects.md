---
title: "union-find-objects"
description: "Create N = 200000 element objects {id, parent, rank}, each its own parent initially, held in a roster array. Run OPS = 300000 union operations from the xorshift64 stream seeded..."
---
Create `N = 200000` element objects `{id, parent, rank}`, each its own
parent initially, held in a roster array. Run `OPS = 300000` union
operations from the xorshift64 stream seeded with `12345` (`y ^= y << 13;
y ^= y >> 7; y ^= y << 17`): `a` is the next stream value mod `N`, `b` the
one after. `find` is iterative with path halving
(`x.parent = x.parent.parent; x = x.parent`); `unite` connects the two
roots by rank, swapping so the higher-rank root stays parent, and bumps
`ra.rank` when the ranks were equal. A final pass finds every element's
root, folds `total = (total * 31 + (root.id + 1)) % 65521`, and counts
distinct roots with an external `seen` array indexed by `root.id`.

Every entry uses the same structure: one real object per element with
`parent` a reference to an element object (itself at first), compared by
identity. Goose has no reference type, so its elements live in a pool
array with `parent` holding the parent's pool index (its own index at
first); the operations are otherwise the same. Two entries need syntax
for the same mechanism: Rust stores `parent` as
`Option<Rc<RefCell<Elem>>>` because a self-referential `Rc` can only be
cloned into its own slot after allocation - the slot is set to
`Some(Rc::clone(&node))` immediately in `new_elem` and is always `Some`
afterwards, with identity by `Rc::ptr_eq`; cp3 declares `parent!: Elem`
(definite assignment, since the constructor cannot name `this` yet) and
sets `node.parent = node` through the bare local right after creation.

Expected stdout (2 lines): `10779` then `856`.
Run: `python benchmarks/runner/run_benchmark.py --only union-find-objects`

## Results

_Updated 2026-12-09T14:17:20 by `python benchmarks/runner/run_benchmark.py --only union-find-objects --reps 3`._

```text
  * union-find-objects  expected = 10779
856 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       24.43    23.68   209.3  124.7  12.21x faster      8.5       57
  go          30.39    30.08   790.7  154.7   9.81x faster     13.5     1752
  cpp         48.76    27.54   156.0   88.9   6.12x faster     11.9       21
  rust        64.19    64.01   427.8  113.3   4.65x faster     18.7      842
  java        141.5    140.9   158.8    6.9   2.11x faster     45.7        2
  js          247.6    238.7   272.6    6.9   1.20x faster     86.3        -
  cp3         298.3    85.81   321.7   55.2       baseline     33.5      533
  python      555.7    541.8   574.9    3.0   1.86x slower     39.9        -
    +  output verified: 8/8 match oracle '10779\n856'

gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 6.12x cpp (49 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 4.65x rust (64 ms), tripwire 1.20x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 9.81x go (30 ms), tripwire 1.00x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 1.20x js (248 ms), tripwire 1.00x
gate: BIG WARN (fix this): union-find-objects: cp3 298 ms is 2.11x java (141 ms), tripwire 1.00x
```
