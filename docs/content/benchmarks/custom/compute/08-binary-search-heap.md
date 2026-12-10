---
title: "binary-search-heap"
description: "Three phases folded into one running total total, starting at 0. Every fold is total = (total 31 + x) % 65521, so the total only matches if all three phases run in the same..."
---
Three phases folded into one running total `total`, starting at 0. Every
fold is `total = (total * 31 + x) % 65521`, so the total only matches if
all three phases run in the same order with the same stream consumption.
The stream is xorshift64 (`y ^= y << 13; y ^= y >> 7; y ^= y << 17`,
64-bit unsigned), advanced once per generated value.

Phase 1 - binary search: build the ascending array `arr[i] = i * 2` for
`i` in `0..499999` (even keys `0..999998`). Then run 200000 searches over
a stream seeded with 777: `target = next % 1000000`, followed by a hand
binary search (`lo = 0`, `hi = N - 1`; while `lo <= hi`:
`mid = (lo + hi) / 2` rounded down; equal sets `found = mid` and stops,
`arr[mid] < target` sets `lo = mid + 1`, otherwise `hi = mid - 1`; a miss
leaves `found = -1`). Fold `found + 1` per search, so a miss folds 0.

Phase 2 - max-heap: continuing the same phase-1 stream, push 200000
values `next % 1000000` into a hand-written 0-indexed max-heap (parent
`(i - 1) / 2`, children `2i + 1` and `2i + 2`; sift up on push, sift down
on pop choosing the larger child, the left child on a tie). Then pop all
200000 values in descending order, folding `v % 65521` per pop.

Phase 3 - Dijkstra: a directed graph on 20000 nodes, stored as arrays of
vectors (parallel target and weight lists per node; duplicates kept, no
`j == i` case arises at this size, so every node has out-degree 4 and
there are 80000 edges). Construction, `i` in `0..19999`, for each `j` in
`[(i+1)%V, (i*7+3)%V, (i*13+29)%V, (i*31+101)%V]` with `j != i`: advance
a fresh stream seeded with 4242 and append edge `(j, w)` with
`w = 1 + (next % 97)`, in construction order. Dijkstra from node 0:
`dist` init `1000000000` with `dist[0] = 0`, driven by a hand-written
min-heap of `(dist, node)` pairs (two parallel arrays, compared by dist
then node id, same sift shape choosing the smaller child, left on a tie).
Pop the minimum; skip the entry if its dist is greater than `dist[node]`
or the node is already visited; otherwise mark visited, fold
`d % 65521`, and relax the outgoing edges in adjacency order, pushing
`(nd, v)` on every strict `nd < dist[v]` improvement. Every node is
finalised. A* is not included; Dijkstra via the hand min-heap is the
priority-queue phase.

Constants: `SORTED_N = 500000`, `SEARCHES = 200000`, `HEAP_N = 200000`,
`V = 20000`, `MOD = 65521`, `INF = 1000000000`, search/heap stream seed
`777`, graph stream seed `4242`.

Rules: the binary search and both heaps are hand-written in every entry;
the standard library is used only for plain arrays/vectors and IO. No
library search, sorting, or heap types and no external packages.

Expected stdout (2 lines): `20000` then `28904`.
Run: `python benchmarks/runner/run_benchmark.py --only binary-search-heap`

Deviations: only return-plumbing for the popped `(dist, node)` pair
differs by language (tuple or multiple returns, a small entry
object, a pair array, or globals in Goose); the sift comparisons and
update order are identical. Go's slice helpers return the slice because
appending can reallocate it. Java holds the unsigned 64-bit stream in a
signed `long`, so it uses the logical right shift and unsigned remainder;
the bit pattern and values are the same. JavaScript keeps the stream in
`BigInt` with an explicit 64-bit mask. Goose has no references, so graph
nodes live in a pool struct array and `adjTo`/`adjW` hold pool indices
(`i64[..4]`, the maximum out-degree); all operations are otherwise
identical.

## Results

_Updated 2026-12-09T14:39:10 by `python benchmarks/runner/run_benchmark.py --only binary-search-heap --reps 3`._

```text
  * binary-search-heap  expected = 20000
28904 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       67.19    66.82   249.3   82.4  4.91x faster      9.8       61
  rust        77.14    72.73   348.6   95.1  4.28x faster     12.9      845
  go          84.00    80.24   625.1  119.1  3.93x faster     16.2     1756
  cpp         91.26    69.92   189.6   54.6  3.62x faster     13.4       25
  js          229.6    229.1   238.6    2.3  1.44x faster     65.2        -
  java        300.1    298.0   307.4    1.6  1.10x faster    118.5        5
  cp3         330.1    164.3   331.7   34.9      baseline     17.3      545
  python     1692.8   1691.9  1721.0    1.0  5.13x slower     39.1        -
    +  output verified: 8/8 match oracle '20000\n28904'

gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 3.62x cpp (91 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 4.28x rust (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 3.93x go (84 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 1.44x js (230 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-search-heap: cp3 330 ms is 1.10x java (300 ms), tripwire 1.00x
```
