# graph-adj-list - node-object graph, BFS + iterative DFS

Create 50000 node objects `{id, adj, visited}`, where `adj` is a list of
references to neighbouring node objects. A roster array holds every node
for creation and for resetting `visited`; traversal itself goes through
the `adj` references.

Edges: for each `i` in `0..49999` and each
`j` in `[(i+1)%V, (i*7+3)%V, (i*13+29)%V, (i*31+101)%V]` with `j != i`,
append node `j` to node `i`'s `adj` and node `i` to node `j`'s `adj`
(undirected, duplicates kept, append order identical in every entry;
every node ends up with degree 8).

Then BFS from node 0 with a queue of node references (head index,
mark `visited` on enqueue, fold on dequeue), reset `visited` via the
roster, then iterative DFS from node 0 with an explicit stack of node
references (mark `visited` on push, fold on pop, neighbours pushed in
`adj` order so they pop in reverse). Each fold is
`total = (total * 31 + (id + 1)) % 65521` into one running total.

Constants: `VERTICES = 50000`, `MOD = 65521`.

Expected stdout (2 lines): `50000` then `57288`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only graph-adj-list`

Deviations: Rust uses `Rc<RefCell<Node>>` references (the cyclic graph
simply leaks at exit). Goose has no references, so its nodes live in a
pool struct array and `adj` holds pool indices (`i64[..8]`, the maximum
degree); all operations are otherwise identical. C++ `new` nodes and
the Rust cycles are likewise simply reclaimed at exit.
