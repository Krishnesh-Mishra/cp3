# string-builder - hand-written builder vs quadratic concat

Generate pieces from an xorshift64 stream seeded with `2468`
(`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`). Each piece is 6
codes drawn in order: a letter code `97 + (next % 26)`, then five
digit codes `48 + (next % 10)`.

Phase 1 appends `PIECES = 100000` pieces to a hand-written `Builder`
holding one growable code array `buf`: `appendPiece` stores the
piece's codes one by one through `appendCode`, and `toCodes` returns
the array itself. Every 10000 pieces (`SNAP_EVERY`) the snapshot
`toCodes()` is folded into the running total,
`total = (total * 31 + (len % 65521)) % 65521`, followed by a rolling
fold `h = (h * 31 + code) % 65521` over only the last 16 codes of the
snapshot (`buf[len-16..len]`), itself folded the same way. After the
last piece the full length (600000) and a rolling fold over all
600000 codes are folded the same way.

Phase 2 repeats the naive string-concatenation cost: starting from
an empty code array, the same stream is regenerated from seed 2468
and its first `CONCAT_PIECES = 1000` pieces are appended by hand
copying the whole accumulated array plus the new piece into a fresh
array at every step (the quadratic copy loop is written out in every
entry). The final length and a rolling fold over all 6000 codes are
folded into the same total.

Every entry uses the same `Builder { buf }` object with
`appendCode` / `appendPiece` / `toCodes`, storing integer codes in a
growable array; no entry uses its language's string builder, string
concatenation or `join` as the mechanism. Unavoidable
syntax/ownership differences only: Goose has no classes or methods,
so its `Builder` is a plain struct mutated by free functions taking
`Builder&`, `toCodes` returns a slice view of `buf`, and the concat
step assigns `copy(t)` because a resizable value cannot be moved
implicitly; Java uses `>>>`/`remainderUnsigned` and JavaScript
`BigInt` masking for the unsigned 64-bit stream. The concat count is
1000 pieces (about 3M hand copies) rather than more so the Python
entry finishes in about a second; the quadratic copying itself is
identical everywhere.

Constants: `SEED = 2468`, `PIECES = 100000`, `SNAP_EVERY = 10000`,
`CONCAT_PIECES = 1000`, `MOD = 65521`.

Expected stdout (2 lines): `600000` then `26015`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only string-builder`
