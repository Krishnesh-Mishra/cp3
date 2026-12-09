import weakref

DEPTH = 14
PASSES = 4
MOD = 65521


class Node:
    def __init__(self, value, parent):
        self.value = value
        self.parent = weakref.ref(parent) if parent is not None else None
        self.left = None
        self.right = None


def build(depth, parent, idx):
    node = Node(((idx * 31 + 7) % 10007) + 1, parent)
    if depth > 0:
        node.left = build(depth - 1, node, idx * 2)
        node.right = build(depth - 1, node, idx * 2 + 1)
    return node


def visit(node, total):
    total = (total * 31 + node.value) % MOD
    ref = node.parent
    while ref is not None:
        p = ref()
        if p is None:
            break
        total = (total * 31 + p.value) % MOD
        ref = p.parent
    if node.left is not None:
        total = visit(node.left, total)
    if node.right is not None:
        total = visit(node.right, total)
    return total


def main():
    root = build(DEPTH, None, 1)
    total = 0
    for _pass in range(PASSES):
        total = visit(root, total)
    print(32767)
    print(total)


if __name__ == "__main__":
    main()
