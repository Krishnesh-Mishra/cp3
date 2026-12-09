N = 100000
MAXLVL = 12
MOD = 65521


class Node:
    def __init__(self, key, level):
        self.key = key
        self.forward = [None] * level


head = Node(-1, MAXLVL)
size = 0
total = 0


def level_of(key):
    z = ((key + 1) * 2654435761) % 4294967296
    level = 1
    while z >= 2147483648 and level < MAXLVL:
        level += 1
        z = (z * 2) % 4294967296
    return level


def descent(key, update):
    cur = head
    for lvl in range(MAXLVL - 1, -1, -1):
        while cur.forward[lvl] is not None and cur.forward[lvl].key < key:
            cur = cur.forward[lvl]
        update[lvl] = cur


def insert(key):
    global size
    update = [head] * MAXLVL
    descent(key, update)
    lev = level_of(key)
    node = Node(key, lev)
    for lvl in range(lev):
        node.forward[lvl] = update[lvl].forward[lvl]
        update[lvl].forward[lvl] = node
    size += 1


def remove(key):
    global size
    update = [head] * MAXLVL
    descent(key, update)
    found = update[0].forward[0]
    if found is not None and found.key == key:
        lev = level_of(key)
        for lvl in range(lev):
            update[lvl].forward[lvl] = found.forward[lvl]
        size -= 1


def search(key):
    global total
    cur = head
    steps = 0
    for lvl in range(MAXLVL - 1, -1, -1):
        while cur.forward[lvl] is not None and cur.forward[lvl].key <= key:
            cur = cur.forward[lvl]
            steps += 1
    total = (total * 31 + steps) % MOD
    if cur.key == key:
        total = (total * 31 + 1) % MOD


def main():
    for key in range(N):
        insert(key)
    for key in range(N):
        search(key)
    for key in range(0, N, 2):
        remove(key)
    for key in range(N):
        search(key)
    print(size)
    print(total)


if __name__ == "__main__":
    main()
