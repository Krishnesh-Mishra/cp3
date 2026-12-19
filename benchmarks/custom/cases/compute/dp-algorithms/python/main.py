MOD = 65521
MASK64 = (1 << 64) - 1


def xs_next(x):
    y = x & MASK64
    y ^= (y << 13) & MASK64
    y ^= y >> 7
    y ^= (y << 17) & MASK64
    return y & MASK64


def main():
    total = 0

    # Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
    WA = 701
    r = 555
    sa = [0] * 700
    for i in range(700):
        r = xs_next(r)
        sa[i] = r % 20
    ta = [0] * 700
    for i in range(700):
        r = xs_next(r)
        ta[i] = r % 20
    dpA = [0] * (WA * WA)
    for i in range(1, WA):
        for j in range(1, WA):
            if sa[i - 1] == ta[j - 1]:
                dpA[i * WA + j] = dpA[(i - 1) * WA + (j - 1)] + 1
            else:
                best = dpA[(i - 1) * WA + j]
                left = dpA[i * WA + (j - 1)]
                if left > best:
                    best = left
                dpA[i * WA + j] = best
    total = (total * 31 + dpA[700 * WA + 700]) % MOD

    # Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
    WB = 401
    r = 555
    ea = [0] * 400
    for i in range(400):
        r = xs_next(r)
        ea[i] = r % 26
    eb = [0] * 400
    for i in range(400):
        r = xs_next(r)
        eb[i] = r % 26
    dpB = [0] * (WB * WB)
    for i in range(WB):
        dpB[i * WB + 0] = i
    for j in range(WB):
        dpB[0 * WB + j] = j
    for i in range(1, WB):
        for j in range(1, WB):
            cost = 1
            if ea[i - 1] == eb[j - 1]:
                cost = 0
            best = dpB[(i - 1) * WB + j] + 1
            ins = dpB[i * WB + (j - 1)] + 1
            if ins < best:
                best = ins
            sub = dpB[(i - 1) * WB + (j - 1)] + cost
            if sub < best:
                best = sub
            dpB[i * WB + j] = best
    total = (total * 31 + dpB[400 * WB + 400]) % MOD

    # Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
    WC = 3001
    r = 555
    weights = [0] * 300
    values = [0] * 300
    for i in range(300):
        r = xs_next(r)
        weights[i] = 1 + (r % 50)
        r = xs_next(r)
        values[i] = 1 + (r % 100)
    dpC = [0] * (301 * WC)
    for i in range(1, 301):
        wi = weights[i - 1]
        vi = values[i - 1]
        for cap in range(WC):
            if wi <= cap:
                best = dpC[(i - 1) * WC + cap]
                take = dpC[(i - 1) * WC + (cap - wi)] + vi
                if take > best:
                    best = take
                dpC[i * WC + cap] = best
            else:
                dpC[i * WC + cap] = dpC[(i - 1) * WC + cap]
    total = (total * 31 + dpC[300 * WC + 3000]) % MOD

    # Phase D: Floyd-Warshall, N = 110, flat N x N table.
    N = 110
    INF = 1000000000
    r = 555
    dist = [INF] * (N * N)
    for i in range(N):
        dist[i * N + i] = 0
    for i in range(N):
        targets = [(i + 1) % N, (i * 7 + 3) % N, (i * 13 + 29) % N]
        for j in targets:
            if j != i:
                r = xs_next(r)
                w = 1 + (r % 97)
                if w < dist[i * N + j]:
                    dist[i * N + j] = w
    for k in range(N):
        for i in range(N):
            for j in range(N):
                cand = dist[i * N + k] + dist[k * N + j]
                if cand < dist[i * N + j]:
                    dist[i * N + j] = cand
    for i in range(N):
        total = (total * 31 + (dist[i] % MOD)) % MOD

    print(4)
    print(total)


if __name__ == "__main__":
    main()
