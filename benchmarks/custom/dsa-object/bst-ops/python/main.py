ITERATIONS = 100_000
KEY_MOD = 1_000_000
MOD = 65521
MASK = (1 << 64) - 1

size = 0


class Node:
    def __init__(self, key, left, right):
        self.key = key
        self.left = left
        self.right = right


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def insert(root, key):
    global size
    if root is None:
        size += 1
        return Node(key, None, None)
    if key < root.key:
        root.left = insert(root.left, key)
    elif key > root.key:
        root.right = insert(root.right, key)
    return root


# Search returns steps when found and -steps when not found (0 for an
# empty tree); steps counts the nodes visited.
def search(root, key):
    if root is None:
        return 0
    if key == root.key:
        return 1
    if key < root.key:
        rest = search(root.left, key)
    else:
        rest = search(root.right, key)
    if rest > 0:
        return rest + 1
    if rest < 0:
        return rest - 1
    return -1


def min_key(root):
    if root.left is None:
        return root.key
    return min_key(root.left)


def delete_node(root, key):
    global size
    if root is None:
        return None
    if key < root.key:
        root.left = delete_node(root.left, key)
        return root
    if key > root.key:
        root.right = delete_node(root.right, key)
        return root
    if root.left is None:
        size -= 1
        return root.right
    if root.right is None:
        size -= 1
        return root.left
    succ = min_key(root.right)
    root.key = succ
    root.right = delete_node(root.right, succ)
    return root


def main():
    root = None
    r = 12345
    for _i in range(ITERATIONS):
        r = xs_next(r)
        key = r % KEY_MOD
        root = insert(root, key)

    total = 0
    found_count2 = 0
    r = 12345
    for _i in range(ITERATIONS):
        r = xs_next(r)
        key = r % KEY_MOD
        result = search(root, key)
        steps = result if result >= 0 else -result
        total = (total * 31 + steps) % MOD
        if result > 0:
            total = (total * 31 + key) % MOD
            found_count2 += 1

    r = 12345
    for i in range(ITERATIONS):
        r = xs_next(r)
        key = r % KEY_MOD
        if i % 2 == 0:
            root = delete_node(root, key)

    r = 12345
    for _i in range(ITERATIONS):
        r = xs_next(r)
        key = r % KEY_MOD
        result = search(root, key)
        steps = result if result >= 0 else -result
        total = (total * 31 + steps) % MOD
        if result > 0:
            total = (total * 31 + key) % MOD

    print(size)
    print(total)


if __name__ == "__main__":
    main()
