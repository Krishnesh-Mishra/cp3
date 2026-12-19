# binary-search-heap - binary search, max-heap, Dijkstra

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only binary-search-heap`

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
