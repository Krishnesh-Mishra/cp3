LEN = 200000
MOD = 65521
MASK = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def main():
    state = 31337
    seq = []
    for _i in range(LEN):
        state = xs_next(state)
        seq.append(state % 4)

    counts = [0, 0, 0, 0]
    total = 0
    for pos in range(LEN - 1, -1, -1):
        c = 3 - seq[pos]
        total = (total * 31 + c) % MOD
        counts[c] += 1
    for i in range(4):
        total = (total * 31 + (counts[i] % MOD)) % MOD

    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
