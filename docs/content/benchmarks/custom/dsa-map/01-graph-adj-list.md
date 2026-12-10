---
title: "graph-adj-list"
description: "Create 50000 node objects {id, adj, visited}, where adj is a list of references to neighbouring node objects. A roster array holds every node for creation and for resetting..."
---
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
Run: `python benchmarks/runner/run_benchmark.py --only graph-adj-list`

Deviations: Rust uses `Rc<RefCell<Node>>` references (the cyclic graph
simply leaks at exit). Goose has no references, so its nodes live in a
pool struct array and `adj` holds pool indices (`i64[..8]`, the maximum
degree); all operations are otherwise identical. C++ `new` nodes and
the Rust cycles are likewise simply reclaimed at exit.

## Results

_Updated 2026-12-09T14:17:52 by `python benchmarks/runner/run_benchmark.py --only graph-adj-list --reps 3`._

```text
  * graph-adj-list  expected = 50000
57288 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  --------------------------------------------------------------------------
  goose       23.39    21.91   222.0  129.2  14.42x faster      8.2       58
  go          31.50    31.36   695.4  151.7  10.71x faster     19.0     1752
  cpp         34.94    34.05   201.1  106.8   9.65x faster     11.7       22
  rust        45.36    43.88   461.9  131.1   7.44x faster     14.1      845
  js          105.6    104.7   107.8    1.5   3.19x faster     75.9        -
  java        117.0    103.9   137.0   14.0   2.88x faster     52.1        2
  python      148.2    146.8   151.5    1.6   2.27x faster     25.8        -
  cp3         337.2    119.0   356.3   48.7       baseline     22.4      538
    +  output verified: 8/8 match oracle '50000\n57288'

gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 9.65x cpp (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 7.44x rust (45 ms), tripwire 1.20x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 10.71x go (31 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 3.19x js (106 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 2.27x python (148 ms), tripwire 1.00x
gate: BIG WARN (fix this): graph-adj-list: cp3 337 ms is 2.88x java (117 ms), tripwire 1.00x
```
