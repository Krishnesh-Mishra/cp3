VERTICES = 200000
MOD = 65521


def main():
    adj = []
    for _ in range(VERTICES):
        adj.append([])
    visited = [False] * VERTICES

    # Undirected edges, appended in the same order in every entry.
    for i in range(VERTICES):
        targets = [(i + 1) % VERTICES, (i * 3 + 7) % VERTICES,
                   (i * 7 + 3) % VERTICES, (i * 13 + 29) % VERTICES,
                   (i * 31 + 101) % VERTICES]
        for j in targets:
            if j != i:
                adj[i].append(j)
                adj[j].append(i)

    total = 0
    visited_count = 0

    # BFS from 0: mark visited when enqueued, fold when dequeued.
    queue = []
    visited[0] = True
    queue.append(0)
    qh = 0
    while qh < len(queue):
        cur = queue[qh]
        qh += 1
        total = (total * 31 + (cur + 1)) % MOD
        visited_count += 1
        for nb in adj[cur]:
            if not visited[nb]:
                visited[nb] = True
                queue.append(nb)

    for i in range(VERTICES):
        visited[i] = False

    # Iterative DFS from 0: mark visited on push, fold on pop;
    # neighbours are pushed in adj order, so they pop in reverse.
    stack = []
    visited[0] = True
    stack.append(0)
    while stack:
        cur = stack.pop()
        total = (total * 31 + (cur + 1)) % MOD
        visited_count += 1
        for nb in adj[cur]:
            if not visited[nb]:
                visited[nb] = True
                stack.append(nb)

    for i in range(VERTICES):
        visited[i] = False

    # Components pass: BFS (same queue discipline, no folding) from every
    # unvisited start node; fold the component count once at the end.
    components = 0
    for s in range(VERTICES):
        if not visited[s]:
            components += 1
            queue = []
            visited[s] = True
            queue.append(s)
            qh = 0
            while qh < len(queue):
                cur = queue[qh]
                qh += 1
                for nb in adj[cur]:
                    if not visited[nb]:
                        visited[nb] = True
                        queue.append(nb)
    total = (total * 31 + components) % MOD

    print(VERTICES)
    print(total)


if __name__ == "__main__":
    main()
