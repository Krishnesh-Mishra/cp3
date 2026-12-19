# graph-big-traversal - big int-adjacency graph, BFS + iterative DFS + components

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only graph-big-traversal`

Deviations: Goose pool-of-rows adjacency and separate visited array (see
above); C++ `char` visited array. No other deviations.
