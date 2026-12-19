"""k-nucleotide (python entry) -- deterministic k-mer counting over a
generated base sequence. Counts live in a hand-written list indexed by
the base-4 code of each k-mer; no built-in associative/set table is
used. The u64 stream is masked back to 64 bits after every operation
that can overflow.

Run:   python main.py

Expected output: 200000 then 32755.
"""

LEN = 200000
MOD = 65521

MASK = (1 << 64) - 1


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def main():
    r = 99991
    seq = [0] * LEN
    for i in range(LEN):
        r = xs_next(r)
        seq[i] = r % 4

    total = 0
    for k in (1, 2, 3, 4):
        size = 1
        for _t0 in range(k):
            size = size * 4
        counts = [0] * size
        for pos in range(LEN - k + 1):
            idx = 0
            for t in range(k):
                idx = idx * 4 + seq[pos + t]
            counts[idx] += 1
        max_idx = 0
        max_count = 0
        for s_idx in range(size):
            if counts[s_idx] > max_count:
                max_count = counts[s_idx]
                max_idx = s_idx
        for f in range(size):
            total = (total * 31 + (counts[f] % MOD)) % MOD
        total = (total * 31 + max_idx) % MOD
        total = (total * 31 + (max_count % MOD)) % MOD

    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
