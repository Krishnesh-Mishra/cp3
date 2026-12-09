N = 11
MOD = 65521


def main():
    perm = [0] * N
    for i in range(N):
        perm[i] = i + 1
    temp = [0] * N
    count = [0] * (N + 1)
    for m in range(1, N + 1):
        count[m] = m
    fact = 1
    for i in range(2, N + 1):
        fact *= i
    max_flips = 0
    total = 0
    for p in range(fact):
        for i in range(N):
            temp[i] = perm[i]
        flips = 0
        while temp[0] != 1:
            k = temp[0]
            lo = 0
            hi = k - 1
            while lo < hi:
                t = temp[lo]
                temp[lo] = temp[hi]
                temp[hi] = t
                lo += 1
                hi -= 1
            flips += 1
        if flips > max_flips:
            max_flips = flips
        if p % 2 == 0:
            total = (total * 31 + flips) % MOD
        else:
            total = ((total * 31 - flips) % MOD + MOD) % MOD
        if p + 1 < fact:
            m = 2
            while m <= N:
                first = perm[0]
                for j in range(m - 1):
                    perm[j] = perm[j + 1]
                perm[m - 1] = first
                if count[m] > 1:
                    count[m] -= 1
                    break
                count[m] = m
                m += 1
    print(max_flips)
    print(total)


if __name__ == "__main__":
    main()
