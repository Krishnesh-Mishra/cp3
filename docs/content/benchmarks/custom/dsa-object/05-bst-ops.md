---
title: "bst-ops"
description: "A plain (unbalanced) binary search tree of nodes {key, left, right} holds i64 keys. Recursive insert returns a new leaf for an empty slot and leaves duplicates unchanged;..."
---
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
Run: `python benchmarks/runner/run_benchmark.py --only bst-ops`

## Results

_Updated 2026-12-09T14:18:29 by `python benchmarks/runner/run_benchmark.py --only bst-ops --reps 3`._

```text
  * bst-ops  expected = 46406
45716 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       85.87    84.15   312.4   81.6  5.23x faster      6.5       58
  go          86.32    84.46   665.9  120.2  5.20x faster      8.3     1754
  cpp         94.66    79.09   262.3   69.9  4.75x faster      7.7       24
  rust        106.1    87.62   550.6  105.6  4.23x faster      7.7      840
  java        148.9    148.0   151.7    1.3  3.02x faster     42.8        2
  js          251.3    250.5   252.2    0.3  1.79x faster     61.0        -
  cp3         449.3    235.6   467.7   33.6      baseline     19.4      522
  python     1007.5   1007.0  1019.6    0.7  2.24x slower     22.9        -
    +  output verified: 8/8 match oracle '46406\n45716'

gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 4.75x cpp (95 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 4.23x rust (106 ms), tripwire 1.20x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 5.20x go (86 ms), tripwire 1.00x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 1.79x js (251 ms), tripwire 1.00x
gate: BIG WARN (fix this): bst-ops: cp3 449 ms is 3.02x java (149 ms), tripwire 1.00x
```
