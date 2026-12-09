VERTICES = 50000
MOD = 65521


class Node:
    def __init__(self, id):
        self.id = id
        self.adj = []
        self.visited = False


def main():
    nodes = []
    for i in range(VERTICES):
        nodes.append(Node(i))

    for i in range(VERTICES):
        a = nodes[i]
        targets = [(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                   (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES]
        for j in targets:
            if j != i:
                b = nodes[j]
                a.adj.append(b)
                b.adj.append(a)

    total = 0
    visited_count = 0

    # BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
    queue = []
    root = nodes[0]
    root.visited = True
    queue.append(root)
    qh = 0
    while qh < len(queue):
        cur = queue[qh]
        qh += 1
        total = (total * 31 + (cur.id + 1)) % MOD
        visited_count += 1
        for nb in cur.adj:
            if not nb.visited:
                nb.visited = True
                queue.append(nb)

    for n in nodes:
        n.visited = False

    # Iterative DFS from nodes[0]: mark visited on push, fold on pop;
    # neighbours are pushed in adj order, so they pop in reverse.
    stack = []
    root = nodes[0]
    root.visited = True
    stack.append(root)
    while stack:
        cur = stack.pop()
        total = (total * 31 + (cur.id + 1)) % MOD
        visited_count += 1
        for nb in cur.adj:
            if not nb.visited:
                nb.visited = True
                stack.append(nb)

    print(VERTICES)
    print(total)


if __name__ == "__main__":
    main()
