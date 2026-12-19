LEN = 500_000
PATLEN = 16
MOD = 65521
MASK = (1 << 64) - 1


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def main():
    r = 86420
    text = []
    for _i in range(LEN):
        r = xs_next(r)
        text.append(r % 4)

    pattern = []
    for _p in range(PATLEN):
        r = xs_next(r)
        pattern.append(r % 4)

    plants = [1000, 100000, 250000, 499000]
    for plant in range(len(plants)):
        pos = plants[plant]
        for k in range(PATLEN):
            text[pos + k] = pattern[k]

    pi = [0] * PATLEN
    pk = 0
    for i in range(1, PATLEN):
        while pk > 0 and pattern[pk] != pattern[i]:
            pk = pi[pk - 1]
        if pattern[pk] == pattern[i]:
            pk += 1
        pi[i] = pk

    total = 0
    for f in range(PATLEN):
        total = (total * 31 + pi[f]) % MOD

    count = 0
    j = 0
    for i in range(LEN):
        while j > 0 and text[i] != pattern[j]:
            j = pi[j - 1]
        if text[i] == pattern[j]:
            j += 1
        if j == PATLEN:
            count += 1
            total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD
            j = pi[j - 1]
    total = (total * 31 + count) % MOD

    print(count)
    print(total)


if __name__ == "__main__":
    main()
