# base64-hex (python entry) -- hand hex encode, hand base64 encode, tail
# padding and hand base64 decode over LEN bytes from xorshift64 seeded
# with 11223. No library base64/hex codec is used anywhere.
#
# Run:    python main.py

LEN = 300003
MOD = 65521
MASK = 0xFFFFFFFFFFFFFFFF
ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def main():
    byts = []
    state = 11223
    for _i in range(LEN):
        state = xs_next(state)
        byts.append(state % 256)

    total = 0

    # Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
    # table[d]. Fold each digit value (hi, then lo) itself, 0..15.
    for i in range(LEN):
        b = byts[i]
        hi = b // 16
        lo = b % 16
        total = (total * 31 + hi) % MOD
        total = (total * 31 + lo) % MOD

    # Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
    # in order; LEN is divisible by 3, so there are no '=' pads here.
    i = 0
    while i < LEN:
        b0 = byts[i]
        b1 = byts[i + 1]
        b2 = byts[i + 2]
        n = (b0 << 16) | (b1 << 8) | b2
        idx0 = (n >> 18) & 63
        idx1 = (n >> 12) & 63
        idx2 = (n >> 6) & 63
        idx3 = n & 63
        total = (total * 31 + ord(ALPHABET[idx0])) % MOD
        total = (total * 31 + ord(ALPHABET[idx1])) % MOD
        total = (total * 31 + ord(ALPHABET[idx2])) % MOD
        total = (total * 31 + ord(ALPHABET[idx3])) % MOD
        i += 3

    # Phase 3: tail padding. Missing bytes are zero for the index
    # computation; pad positions fold '=' (61) instead of a code.
    n1 = 200 << 16
    t0 = (n1 >> 18) & 63
    t1 = (n1 >> 12) & 63
    total = (total * 31 + ord(ALPHABET[t0])) % MOD
    total = (total * 31 + ord(ALPHABET[t1])) % MOD
    total = (total * 31 + 61) % MOD
    total = (total * 31 + 61) % MOD

    n2 = (200 << 16) | (201 << 8)
    u0 = (n2 >> 18) & 63
    u1 = (n2 >> 12) & 63
    u2 = (n2 >> 6) & 63
    total = (total * 31 + ord(ALPHABET[u0])) % MOD
    total = (total * 31 + ord(ALPHABET[u1])) % MOD
    total = (total * 31 + ord(ALPHABET[u2])) % MOD
    total = (total * 31 + 61) % MOD

    # Phase 4: hand-decode. Regenerate the Phase 2 indices from the
    # bytes identically, decode each triple back to bytes, fold them.
    j = 0
    while j < LEN:
        b0 = byts[j]
        b1 = byts[j + 1]
        b2 = byts[j + 2]
        n = (b0 << 16) | (b1 << 8) | b2
        idx0 = (n >> 18) & 63
        idx1 = (n >> 12) & 63
        idx2 = (n >> 6) & 63
        idx3 = n & 63
        d0 = (idx0 << 2) | (idx1 >> 4)
        d1 = ((idx1 & 15) << 4) | (idx2 >> 2)
        d2 = ((idx2 & 3) << 6) | idx3
        total = (total * 31 + d0) % MOD
        total = (total * 31 + d1) % MOD
        total = (total * 31 + d2) % MOD
        j += 3

    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
