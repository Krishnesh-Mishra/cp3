---
title: "graph-big-traversal"
description: "Build a big undirected graph of 200000 nodes as a list of int adjacency arrays (neighbour ids, not node objects, unlike graph-adj-list), with a separate visited bool array...."
---
Build a big undirected graph of 200000 nodes as a list of int adjacency
arrays (neighbour ids, not node objects, unlike `graph-adj-list`), with a
separate `visited` bool array. Scales the `graph-adj-list` adjacency idea
to a big graph.

Edges: for each `i` in `0..199999` and each
`j` in `[(i+1)%V, (i*3+7)%V, (i*7+3)%V, (i*13+29)%V, (i*31+101)%V]` with
`j != i`, append `j` to `adj[i]` and `i` to `adj[j]` (undirected,
duplicates kept, append order identical in every entry; every node ends
up with degree 10, and the `(i+1)%V` ring edge guarantees connectivity).

Then BFS from node 0 with an int queue array (head index, mark `visited`
on enqueue, fold on dequeue, count visited), reset `visited` to false,
then iterative DFS from node 0 with an explicit int stack array (push
root and mark, fold on pop, push unvisited neighbours in `adj` order so
they pop in reverse, marking on push), reset `visited` again, then a
components pass: for each unvisited `s` in `0..V-1`, count one component
and BFS from `s` with the same queue discipline (no folding) marking all
reachable nodes. Each BFS/DFS fold is
`total = (total * 31 + (id + 1)) % 65521` into one running total; the
component count is folded once at the end as
`total = (total * 31 + components) % 65521`.

All traversals are hand-written with explicit queue/stack int arrays;
no graph libraries or external packages, standard library only for basic
arrays and IO. The CP3 entry uses typed `i64[]` adjacency rows. Goose
has no nested int-array list, so its adjacency lives in a pool of per-node
rows (`pool[i].adj` holds int ids, `i64[..16]` covering the maximum
degree 10) with a separate `bool[>..]` visited array; the DFS stack
reuses the logical-size (`sp`) pattern from `graph-adj-list`. C++ uses
a `char` visited array. All other operations are identical.

Constants: `VERTICES = 200000`, `MOD = 65521`.

Expected stdout (2 lines): `200000` then `38831`.
Run: `python benchmarks/runner/run_benchmark.py --only graph-big-traversal`

Deviations: Goose pool-of-rows adjacency and separate visited array (see
above); C++ `char` visited array. No other deviations.

## Results

_Updated 2026-12-09T14:35:55 by `python benchmarks/runner/run_benchmark.py --only graph-big-traversal --reps 3`._

```text
  * graph-big-traversal  expected = 200000
38831 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  goose       107.0    89.97   277.1  65.5  4.72x faster     30.8       58
  go          159.7    155.4   607.8  84.5  3.16x faster     72.2     1752
  cpp         165.4    162.8   341.9  46.0  3.06x faster     29.4       22
  rust        189.9    172.6   427.0  54.0  2.66x faster     46.0      842
  js          468.6    439.5   520.0   8.6  1.08x faster    136.7        -
  java        480.3    454.4   648.6  20.0  1.05x faster    140.8        2
  cp3         505.3    482.4   539.7   5.7      baseline     60.7      556
  python     1126.4   1124.3  1174.8   2.5  2.23x slower     92.4        -
    +  output verified: 8/8 match oracle '200000\n38831'

gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 3.06x cpp (165 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 2.66x rust (190 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 3.16x go (160 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 1.08x js (469 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-big-traversal: cp3 505 ms is 1.05x java (480 ms), tripwire 1.00x
```
