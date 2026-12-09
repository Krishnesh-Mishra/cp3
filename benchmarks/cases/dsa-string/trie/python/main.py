WORDS = 50000
LEN = 8
MOD = 65521
MASK = (1 << 64) - 1


class Node:
    def __init__(self, ch, child, sibling, terminal):
        self.ch = ch
        self.child = child
        self.sibling = sibling
        self.terminal = terminal


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def find_child(start, code):
    cur = start
    while cur is not None:
        if cur.ch == code:
            return cur
        cur = cur.sibling
    return None


def append_child(parent, node):
    if parent.child is None:
        parent.child = node
        return
    cur = parent.child
    while cur.sibling is not None:
        cur = cur.sibling
    cur.sibling = node


def main():
    root = Node(-1, None, None, False)
    node_count = 0

    r = 12345
    for _w in range(WORDS):
        cur = root
        final_node = root
        for _p in range(LEN):
            r = xs_next(r)
            code = r % 26
            found = find_child(cur.child, code)
            if found is not None:
                cur = found
            else:
                node = Node(code, None, None, False)
                node_count += 1
                append_child(cur, node)
                cur = node
            final_node = cur
        final_node.terminal = True

    total = 0

    r = 12345
    for _w in range(WORDS):
        cur = root
        alive = True
        last_code = 0
        for _p in range(LEN):
            r = xs_next(r)
            code = r % 26
            last_code = code
            if alive:
                found = find_child(cur.child, code)
                if found is not None:
                    cur = found
                else:
                    alive = False
        found_word = alive and cur.terminal
        total = (total * 31 + (1 if found_word else 0)) % MOD
        total = (total * 31 + last_code) % MOD

    r = 12345
    for _w in range(WORDS):
        cur = root
        alive = True
        last_code = 0
        for p in range(LEN):
            r = xs_next(r)
            code = r % 26
            if p == LEN - 1:
                code = (code + 1) % 26
            last_code = code
            if alive:
                found = find_child(cur.child, code)
                if found is not None:
                    cur = found
                else:
                    alive = False
        found_word = alive and cur.terminal
        total = (total * 31 + (1 if found_word else 0)) % MOD
        total = (total * 31 + last_code) % MOD

    print(node_count)
    print(total)


if __name__ == "__main__":
    main()
