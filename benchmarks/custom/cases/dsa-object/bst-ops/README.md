# bst-ops - insert, search and delete on a plain BST

A plain (unbalanced) binary search tree of nodes `{key, left, right}`
holds `i64` keys. Recursive `insert` returns a new leaf for an empty
slot and leaves duplicates unchanged; recursive `search` counts the
nodes visited on the search path (`steps`) and reports whether the key
was found (it returns `steps` when found and `-steps` when not found,
`0` for an empty tree); recursive Hibbard `deleteNode` splices a
leaf/one-child node out and otherwise copies the successor key (the
minimum of the right subtree) into the node and deletes that successor
key from the right subtree. A global `size` is incremented in `insert`
only when a new node is allocated and decremented in `deleteNode`
only in the leaf/one-child splice branch (so a Hibbard successor
deletion decrements once, when the successor is spliced).

The key stream is regenerated identically for each of the 4 phases
from seed `12345` with xorshift64 (`y ^= y << 13; y ^= y >> 7;
y ^= y << 17`), `ITERATIONS = 100000` and `key = r % 1000000`
(`KEY_MOD`). Phase 1 inserts all generated keys. Phase 2 searches all
keys, folding `total = (total * 31 + steps) % 65521` for every key and
`total = (total * 31 + key) % 65521` for each found key (`MOD = 65521`,
`foundCount2` counted). Phase 3 deletes the keys at even iterations
only. Phase 4 repeats the phase-2 searches and folds.

Every entry uses the same real node objects linked by `left`/`right`
(cp3 class references, C++ pointers, Rust `Option<Box<Node>>`, Go
pointers, Java references, JavaScript objects, plain Python objects),
with the same fields, helpers, recursion, phases and folds. Forced
syntax/representation differences only: Goose has no references, so
its nodes live in a pool array linked by `i64` index (`-1` is null);
Rust's global `size` is a `static mut` updated in `unsafe` blocks and
its insert/delete move child ownership with `take()`; cp3 field writes
go through bare-`Node` setter helpers because writes through a
`Node | null` binding do not dereference in codegen (the linked-list
`setNext` pattern), and its `u64` stream value is converted to the
`i64` key with `parseTo<i64>`; Java reproduces the `u64` bit pattern
with `long`, `>>>` and `Long.remainderUnsigned`, and JavaScript
reproduces it with `BigInt` masked to 64 bits.

Expected stdout (2 lines): `46406` then `45716`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only bst-ops`
