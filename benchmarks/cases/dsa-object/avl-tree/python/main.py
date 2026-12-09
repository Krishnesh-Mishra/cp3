N = 100_000
MOD = 65521

g_size = 0
g_steps = 0


class Node:
    def __init__(self, key, height, left, right):
        self.key = key
        self.height = height
        self.left = left
        self.right = right


def height(node):
    if node is None:
        return 0
    return node.height


def balance(node):
    if node is None:
        return 0
    return height(node.left) - height(node.right)


def update_height(node):
    lh = height(node.left)
    rh = height(node.right)
    node.height = 1 + (lh if lh > rh else rh)


def rotate_right(y):
    x = y.left
    t = x.right
    x.right = y
    y.left = t
    update_height(y)
    update_height(x)
    return x


def rotate_left(x):
    y = x.right
    t = y.left
    y.left = x
    x.right = t
    update_height(x)
    update_height(y)
    return y


def insert_key(root, key):
    global g_size
    if root is None:
        g_size += 1
        return Node(key, 1, None, None)
    if key < root.key:
        root.left = insert_key(root.left, key)
    elif key > root.key:
        root.right = insert_key(root.right, key)
    else:
        return root
    update_height(root)
    bal = balance(root)
    if bal > 1 and root.left is not None:
        if key < root.left.key:
            return rotate_right(root)
        if key > root.left.key:
            root.left = rotate_left(root.left)
            return rotate_right(root)
    if bal < -1 and root.right is not None:
        if key > root.right.key:
            return rotate_left(root)
        if key < root.right.key:
            root.right = rotate_right(root.right)
            return rotate_left(root)
    return root


def min_key(node):
    cur = node
    while cur.left is not None:
        cur = cur.left
    return cur.key


def delete_key(root, key):
    global g_size
    if root is None:
        return None
    if key < root.key:
        root.left = delete_key(root.left, key)
    elif key > root.key:
        root.right = delete_key(root.right, key)
    else:
        if root.left is None:
            g_size -= 1
            return root.right
        if root.right is None:
            g_size -= 1
            return root.left
        root.key = min_key(root.right)
        root.right = delete_key(root.right, root.key)
    update_height(root)
    bal = balance(root)
    if bal > 1:
        if balance(root.left) < 0:
            root.left = rotate_left(root.left)
        return rotate_right(root)
    if bal < -1:
        if balance(root.right) > 0:
            root.right = rotate_right(root.right)
        return rotate_left(root)
    return root


def search_key(root, key):
    global g_steps
    if root is None:
        return False
    g_steps += 1
    if key == root.key:
        return True
    if key < root.key:
        return search_key(root.left, key)
    return search_key(root.right, key)


def main():
    global g_steps
    root = None
    total = 0
    for k in range(N):
        root = insert_key(root, k)
    total = (total * 31 + height(root)) % MOD
    for k in range(N):
        g_steps = 0
        found = search_key(root, k)
        total = (total * 31 + g_steps) % MOD
        if found:
            total = (total * 31 + k) % MOD
    for k in range(0, N, 2):
        root = delete_key(root, k)
    total = (total * 31 + height(root)) % MOD
    for k in range(N):
        g_steps = 0
        found = search_key(root, k)
        total = (total * 31 + g_steps) % MOD
        if found:
            total = (total * 31 + k) % MOD
    print(g_size)
    print(total)


if __name__ == "__main__":
    main()
