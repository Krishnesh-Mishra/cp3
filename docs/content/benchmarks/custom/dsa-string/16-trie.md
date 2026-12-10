---
title: "trie"
description: "Generate 50,000 words of length 8 from an xorshift64 stream seeded with 12345 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17), taking each code as the next stream value mod..."
---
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
Run: `python benchmarks/runner/run_benchmark.py --only trie`

## Results

_Updated 2026-12-09T14:15:39 by `python benchmarks/runner/run_benchmark.py --only trie --reps 3`._

```text
  * trie  expected = 264534
25805 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       70.35    69.70   235.3   76.3  5.73x faster     10.6       58
  go          72.20    69.51   851.0  136.1  5.58x faster     16.0     1752
  cpp         91.29    85.98   270.2   70.3  4.41x faster     16.8       21
  rust        120.3    119.1   575.8   96.9  3.35x faster     21.0      843
  java        124.0    122.3   128.5    2.6  3.25x faster     46.4        2
  js          353.4    349.4   388.2    5.9  1.14x faster     86.9        -
  cp3         403.0    181.1   423.1   40.0      baseline     55.8      535
  python      987.6    979.8  1012.4    1.7  2.45x slower     40.0        -
    +  output verified: 8/8 match oracle '264534\n25805'

gate: BIG WARN (fix this): trie: cp3 403 ms is 4.41x cpp (91 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 403 ms is 3.35x rust (120 ms), tripwire 1.20x
gate: BIG WARN (fix this): trie: cp3 403 ms is 5.58x go (72 ms), tripwire 1.00x
gate: BIG WARN (fix this): trie: cp3 403 ms is 1.14x js (353 ms), tripwire 1.00x
gate: BIG WARN (fix this): trie: cp3 403 ms is 3.25x java (124 ms), tripwire 1.00x
```
