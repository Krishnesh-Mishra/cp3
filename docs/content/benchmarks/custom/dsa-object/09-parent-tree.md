---
title: "parent-tree"
description: "Build a full binary tree whose nodes carry parent pointers, then measure the cost of walking upward from every node. Every entry builds the same tree and does the same work;..."
---
Build a full binary tree whose nodes carry parent pointers, then measure
the cost of walking upward from every node. Every entry builds the same
tree and does the same work; the point of the task is how each language
represents the upward link.

## Workload

Constants:

```text
DEPTH = 14
PASSES = 4
MOD = 65521
```

A full binary tree of depth 14 has 32767 nodes. Node values come from the
heap index (root idx=1, children 2*idx and 2*idx+1):

```text
value = ((idx * 31 + 7) % 10007) + 1
```

There is no global counter. `build(depth, parent, idx)` is recursive:
create the node (children null); if depth > 0, assign the left child
`build(depth - 1, <this node>, idx * 2)` and the right child
`build(depth - 1, <this node>, idx * 2 + 1)`.

Each pass is a preorder traversal (visit the node, then its left subtree,
then its right subtree). Processing a node folds its own value, then
climbs the parent chain folding each ancestor's value:

```text
total = (total * 31 + node.value) % MOD
p = parent of node
while p exists:
    total = (total * 31 + p.value) % MOD
    p = parent of p
```

The total carries across all 4 passes (it is not reset).

## Parent-pointer representation

| Language | Parent link | Children |
| --- | --- | --- |
| cpp | **weak** `std::weak_ptr<Node>` (`parent.lock()` per climb step) | `std::shared_ptr<Node>` |
| rust | **weak** `Option<Weak<RefCell<Node>>>` (`upgrade()` per climb step) | `Option<Rc<RefCell<Node>>>` |
| js | **weak** `WeakRef` (`null` at the root, `deref()` to climb) | strong references |
| python | **weak** `weakref.ref` (`None` at the root, call to climb) | strong references |
| go | **strong** `*node` reference | strong `*node` references |
| java | **strong** `Node` reference | strong `Node` references |
| cp3 | **strong** `Node \| null` reference (`CycleRef`, cycle-collected) | strong references |
| goose | pool index `i64` (`-1` at the root; no references exist) | pool indices in a pool array |

C++, Rust, JavaScript and Python use weak references for the upward link,
the idiom for parent pointers that must not keep the parent alive (and
must not create an ownership cycle). Go, Java and cp3 use ordinary strong
references: the Go and Java garbage collectors handle the resulting
parent/child cycles, and cp3's cycle collector does the same. Those
ecosystems do not use weak references for intra-tree parent links.

Goose has no pointer or reference type, so its nodes live in a pool array
and `parent`/`left`/`right` hold pool indices (`-1` for none), like
linked-list/goose. The build, preorder traversal and climb are otherwise
the same.

## Expected stdout

```text
32767
44205
```

## Run

`python benchmarks/runner/run_benchmark.py --only parent-tree`

## Deviations

None. All 8 entries use identical constants, heap-index values, preorder
order and climb folding; only the parent-pointer representation above
differs, per language idiom.

## Results

_Updated 2026-12-09T14:20:05 by `python benchmarks/runner/run_benchmark.py --only parent-tree --reps 3`._

```text
  * parent-tree  expected = 32767
44205 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       20.32    18.85   163.3  123.0  9.54x faster      4.8       57
  go          25.52    24.53   696.0  155.8  7.59x faster      7.1     1752
  rust        31.58    23.03   363.4  139.3  6.13x faster      6.4      840
  java        104.3    76.73   106.8   17.4  1.86x faster     40.5        1
  js          115.3    112.6   124.6    5.3  1.68x faster     45.0        -
  cpp         159.9    148.3   213.0   19.9  1.21x faster      7.4       72
  cp3         193.7    28.41   200.1   69.2      baseline     12.2      518
  python      217.5    216.2   269.5   13.0  1.12x slower     17.1        -
    +  output verified: 8/8 match oracle '32767\n44205'

gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.21x cpp (160 ms), tripwire 1.20x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 6.13x rust (32 ms), tripwire 1.20x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 7.59x go (26 ms), tripwire 1.00x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.68x js (115 ms), tripwire 1.00x
gate: BIG WARN (fix this): parent-tree: cp3 194 ms is 1.86x java (104 ms), tripwire 1.00x
```
