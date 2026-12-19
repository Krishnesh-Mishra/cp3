# avl-tree - self-balancing AVL insert, search, delete

Every entry builds the same AVL tree from plain linked nodes with fields
`key, height, left, right` in that order (leaf `height` = 1, null child
height = 0; children are injected at construction). Keys are the distinct
ascending integers `0..99999` (`N = 100000`, `MOD = 65521`). No entry uses
a library tree, set, map, sort or search shortcut.

Shared helpers in every entry: `height` (null = 0), `balance`
(`height(left) - height(right)`), `updateHeight`
(`1 + max(height(left), height(right))`), and `rotateRight`/`rotateLeft`,
which rewire the three links, update the rotated-down node's height, then
the new subtree root's height, and return the new subtree root.

Insert is recursive. On the way back up it updates height, then applies,
in this order: `balance > 1` and `key < left.key` -> right rotation;
`balance > 1` and `key > left.key` -> left-rotate the left child, then
right rotation; `balance < -1` and `key > right.key` -> left rotation;
`balance < -1` and `key < right.key` -> right-rotate the right child, then
left rotation.

Delete is recursive (Hibbard): a node with two children copies the
successor key (minimum of the right subtree) and recursively deletes that
successor key from the right subtree. On the way back up it updates height,
then rebalances in this order: `balance > 1` - if `balance(left) < 0`,
left-rotate the left child first, then right rotation; `balance < -1` -
if `balance(right) > 0`, right-rotate the right child first, then left
rotation. The global `g_size` counter increments only when insert
allocates a new node, and decrements only in delete's leaf/one-child
splice branches (the successor recursion therefore decrements exactly
once, when the successor - which has no left child - is spliced out).

Search is recursive, increments the global `g_steps` counter once per
node visited, and returns whether the key was found; the caller resets
`g_steps` before each search.

Phases: (1) insert all keys ascending; fold
`total = (total * 31 + height(root)) % MOD`. (2) search every key
`0..99999`: fold `total = (total * 31 + steps) % MOD`, then if found fold
`total = (total * 31 + key) % MOD`. (3) delete every even key ascending
(`0, 2, 4, ...`). (4) fold height as in (1), then repeat the searches of
(2) with the same folding. Output is exactly two lines: the size after
the deletes, then the total. (The tree height is 17 after the inserts
and 16 after the deletes.)

Expected stdout (2 lines): `50000` then `33029`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only avl-tree`

Forced deviations (syntax/ownership only, no algorithmic differences):

- Goose has no references: nodes live in a pool array of the same struct,
  linked by index with `-1` as null, and the recursive operations are
  `recursive fn`. Child indices are checked `!= -1` before indexing
  (balance `> 1` / `< -1` already imply such a child exists).
- Rust uses `Option<Box<Node>>` ownership: insert/delete/rotates take and
  return `Option<Box<Node>>` by value (`take`/`unwrap`), so a rotation
  assigns the moved child's inner link before attaching it as the new
  subtree root's child (final wiring, and the height-update order - old
  root, then new root - are the same). The global counters are
  `AtomicI64` (`fetch_add`/`fetch_sub`/`store`/`load`), and child-key
  reads use `is_some`/`as_ref().unwrap()` guards. Function names are
  snake_case.
- Cp3 field writes through a `Node | null` binding do not dereference in
  code generation (the same limitation the linked-list entry works
  around), so `key`/`left`/`right` writes go through `setKey`/`setLeft`/
  `setRight` helpers taking a bare `Node` parameter; the height write in
  `updateHeight` is direct on its bare `Node` parameter. Reads are
  narrowed through a local binding plus a null guard first. The rotate
  helpers take a bare `Node` but return `Node | null`, because code
  generation does not narrow a guarded local to a bare `Node` return.
  `minKey` also has a compiler-required unreachable return after its
  `while (true)` loop.
- Go has no constructors, so nodes are struct literals injecting `nil`
  children. Null is spelled `null`/`nil`/`None`/`-1`/`nullptr` per
  language, and `max` in `updateHeight` is a ternary or if/else per
  language syntax; both are spelling only.
