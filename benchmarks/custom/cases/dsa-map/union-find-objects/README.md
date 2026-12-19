# union-find-objects - disjoint-set union over element objects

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only union-find-objects`
