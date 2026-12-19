# trie - left-child right-sibling trie

Generate 50,000 words of length 8 from an xorshift64 stream seeded with
12345 (`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`), taking each code
as the next stream value mod 26. Insert every word into a trie, then
regenerate the same stream and search each word, and regenerate it a
third time, bump each word's last code by one mod 26, and search again.
Each search folds `total = (total * 31 + found) % 65521` and then
`total = (total * 31 + lastCode) % 65521`, with `lastCode` the word's
(final, possibly bumped) last code.

Every entry uses the same left-child right-sibling representation: one
node object per trie node with fields `ch` (letter code 0..25; the root
sentinel has `ch = -1`), `child` (first child), `sibling` (next sibling)
and `terminal`. Insert walks the child/sibling chain at each position:
if a node with the code exists it descends into it, otherwise it creates
the node and appends it at the end of the sibling chain, then descends;
after the last code it marks that node terminal. `nodeCount` counts
created nodes and excludes the root sentinel (so it equals the number
of distinct non-empty prefixes). Search walks the same chains and
reports found only when the final node exists and is terminal.

Unavoidable syntax/ownership differences only: Rust holds the same
linked nodes as `Rc<RefCell<Node>>` and clones the handle while walking;
Goose has no references, so its identical node structs live in a pool
array linked by i64 indices (`-1` is null); cp3 writes fields through
bare-`Node` helper parameters; Java uses `>>>`/`remainderUnsigned` and
JavaScript `BigInt` masking for the unsigned 64-bit stream; Go and cp3
spell the 0/1 found flag with an if instead of a ternary.

Constants: `WORDS = 50000`, `LEN = 8`, `MOD = 65521`.

Expected stdout (2 lines): `264534` then `25805`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only trie`
