N = 200000
OPS = 300000
MOD = 65521
MASK = (1 << 64) - 1


class Elem:
    def __init__(self, id):
        self.id = id
        self.parent = None
        self.rank = 0


def xs_next(x):
    y = x & MASK
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def find(x0):
    x = x0
    while x.parent is not x:
        x.parent = x.parent.parent
        x = x.parent
    return x


def unite(a, b):
    ra = find(a)
    rb = find(b)
    if ra is rb:
        return
    if ra.rank < rb.rank:
        ra, rb = rb, ra
    rb.parent = ra
    if ra.rank == rb.rank:
        ra.rank += 1


def main():
    elems = []
    for i in range(N):
        node = Elem(i)
        node.parent = node
        elems.append(node)

    r = 12345
    for _op in range(OPS):
        r = xs_next(r)
        a = r % N
        r = xs_next(r)
        b = r % N
        unite(elems[a], elems[b])

    seen = [False] * N
    components = 0
    total = 0
    for i in range(N):
        root = find(elems[i])
        total = (total * 31 + (root.id + 1)) % MOD
        if not seen[root.id]:
            seen[root.id] = True
            components += 1
    print(components)
    print(total)


if __name__ == "__main__":
    main()
