# parent-tree - upward walk via parent pointers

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

`python benchmarks/custom/runner/run_benchmark.py --only parent-tree`

## Deviations

None. All 8 entries use identical constants, heap-index values, preorder
order and climb folding; only the parent-pointer representation above
differs, per language idiom.
