"""ast-interp (python entry) -- build a generated arithmetic AST of depth 10
in preorder from a xorshift64 stream, count its nodes, then evaluate it
2000 times and fold each result into a running total.

Node kinds: 0 = const (value holds the constant, no children),
1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
Children are constructor-injected; eval normalizes every result with
fold_eval so the values stay in i64 (see README).

Expected output: 742 then 35079.
Run: python main.py
"""

DEPTH = 10
REPEATS = 2000
MOD = 65521
SEED = 99991
MASK = (1 << 64) - 1

rng_state = SEED
created_nodes = 0


class Node:
    def __init__(self, kind, value, left, right):
        self.kind = kind
        self.value = value
        self.left = left
        self.right = right


def fold_eval(v):
    return ((v % MOD) + MOD) % MOD


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def build(depth):
    global rng_state, created_nodes
    rng_state = xs_next(rng_state)
    r = rng_state
    created_nodes += 1
    if depth == 0:
        return Node(0, (r % 100) - 50, None, None)
    kind = 1 + (r % 4)
    if kind == 1:
        left = build(depth - 1)
        return Node(kind, 0, left, None)
    left = build(depth - 1)
    right = build(depth - 1)
    return Node(kind, 0, left, right)


def count_nodes(node):
    if node is None:
        return 0
    return 1 + count_nodes(node.left) + count_nodes(node.right)


def eval_node(node):
    if node is None:
        return 0
    if node.kind == 0:
        return fold_eval(node.value)
    if node.kind == 1:
        return fold_eval(-eval_node(node.left))
    if node.kind == 2:
        return fold_eval(eval_node(node.left) + eval_node(node.right))
    if node.kind == 3:
        return fold_eval(eval_node(node.left) * eval_node(node.right))
    return fold_eval(eval_node(node.left) - eval_node(node.right))


def main():
    root = build(DEPTH)
    node_count = count_nodes(root)
    total = 0
    for _pass in range(REPEATS):
        total = (total * 31 + fold_eval(eval_node(root))) % MOD
    print(node_count)
    print(total)


if __name__ == "__main__":
    main()
