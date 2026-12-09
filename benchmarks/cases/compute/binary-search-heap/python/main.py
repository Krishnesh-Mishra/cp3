SORTED_N = 500000
SEARCHES = 200000
HEAP_N = 200000
VERTICES = 20000
MOD = 65521
INF = 1000000000
MASK = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


# Hand-written 0-indexed max-heap over a plain list: parent (i-1)//2,
# children 2i+1 and 2i+2. The list length is the heap size.
def heap_push_max(heap, v):
    heap.append(v)
    i = len(heap) - 1
    while i > 0:
        p = (i - 1) // 2
        if heap[p] >= heap[i]:
            break
        heap[p], heap[i] = heap[i], heap[p]
        i = p


def heap_pop_max(heap):
    result = heap[0]
    last = heap.pop()
    if heap:
        heap[0] = last
        size = len(heap)
        i = 0
        while True:
            left = 2 * i + 1
            right = 2 * i + 2
            largest = i
            if left < size and heap[left] > heap[largest]:
                largest = left
            if right < size and heap[right] > heap[largest]:
                largest = right
            if largest == i:
                break
            heap[i], heap[largest] = heap[largest], heap[i]
            i = largest
    return result


# Hand-written min-heap of (dist, node) pairs in two parallel lists,
# compared by dist first and then by node id.
def pq_less(hd, hn, a, b):
    if hd[a] != hd[b]:
        return hd[a] < hd[b]
    return hn[a] < hn[b]


def pq_push_min(hd, hn, d, u):
    hd.append(d)
    hn.append(u)
    i = len(hd) - 1
    while i > 0:
        p = (i - 1) // 2
        if not pq_less(hd, hn, i, p):
            break
        hd[p], hd[i] = hd[i], hd[p]
        hn[p], hn[i] = hn[i], hn[p]
        i = p


def pq_pop_min(hd, hn):
    result_d = hd[0]
    result_n = hn[0]
    last_d = hd.pop()
    last_n = hn.pop()
    if hd:
        hd[0] = last_d
        hn[0] = last_n
        size = len(hd)
        i = 0
        while True:
            left = 2 * i + 1
            right = 2 * i + 2
            smallest = i
            if left < size and pq_less(hd, hn, left, smallest):
                smallest = left
            if right < size and pq_less(hd, hn, right, smallest):
                smallest = right
            if smallest == i:
                break
            hd[i], hd[smallest] = hd[smallest], hd[i]
            hn[i], hn[smallest] = hn[smallest], hn[i]
            i = smallest
    return result_d, result_n


def main():
    # Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
    # over the xorshift64 stream seeded with 777.
    arr = [0] * SORTED_N
    for i in range(SORTED_N):
        arr[i] = i * 2
    total = 0
    state = 777
    for _s in range(SEARCHES):
        state = xs_next(state)
        target = state % 1000000
        lo = 0
        hi = SORTED_N - 1
        found = -1
        while lo <= hi:
            mid = (lo + hi) // 2
            mv = arr[mid]
            if mv == target:
                found = mid
                break
            elif mv < target:
                lo = mid + 1
            else:
                hi = mid - 1
        total = (total * 31 + (found + 1)) % MOD

    # Phase 2: continue the same stream; push 200000 values into the
    # hand max-heap, then pop them all in descending order.
    heap = []
    for _h in range(HEAP_N):
        state = xs_next(state)
        heap_push_max(heap, state % 1000000)
    for _h in range(HEAP_N):
        v = heap_pop_max(heap)
        total = (total * 31 + (v % MOD)) % MOD

    # Phase 3: directed graph built from a fresh stream seeded with
    # 4242, then Dijkstra from node 0 driven by the hand min-heap.
    adj_to = [[] for _i in range(VERTICES)]
    adj_w = [[] for _i in range(VERTICES)]
    gs = 4242
    for i in range(VERTICES):
        targets = [(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                   (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES]
        for j in targets:
            if j != i:
                gs = xs_next(gs)
                w = 1 + (gs % 97)
                adj_to[i].append(j)
                adj_w[i].append(w)

    dist = [INF] * VERTICES
    dist[0] = 0
    visited = [False] * VERTICES

    pq_d = []
    pq_n = []
    pq_push_min(pq_d, pq_n, 0, 0)
    while pq_d:
        d, u = pq_pop_min(pq_d, pq_n)
        if d > dist[u] or visited[u]:
            continue
        visited[u] = True
        total = (total * 31 + (d % MOD)) % MOD
        tos = adj_to[u]
        ws = adj_w[u]
        for k in range(len(tos)):
            v = tos[k]
            nd = d + ws[k]
            if nd < dist[v]:
                dist[v] = nd
                pq_push_min(pq_d, pq_n, nd, v)

    print(VERTICES)
    print(total)


if __name__ == "__main__":
    main()
