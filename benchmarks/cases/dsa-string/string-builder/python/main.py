# string-builder -- hand-written Builder over a growable code array:
# appends 100000 pieces of 6 codes each (a letter code and five digit
# codes from an xorshift64 stream seeded with 2468), folding a
# snapshot every 10000 pieces and the full buffer at the end, then
# rebuilds the first 1000 pieces by hand copying into a fresh array
# each step (quadratic concat) and folds that too. Codes are stored
# as ints; no string type is involved.

SEED = 2468
PIECES = 100000
SNAP_EVERY = 10000
CONCAT_PIECES = 1000
MOD = 65521
MASK = (1 << 64) - 1


class Builder:
    def __init__(self):
        self.buf = []

    def appendCode(self, code):
        self.buf.append(code)

    def appendPiece(self, piece):
        for code in piece:
            self.appendCode(code)

    def toCodes(self):
        return self.buf


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


# Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
def fold_range(codes, lo, hi):
    hash = 0
    for i in range(lo, hi):
        hash = (hash * 31 + codes[i]) % MOD
    return hash


def main():
    total = 0
    state = SEED
    b = Builder()
    for p in range(PIECES):
        piece = []
        state = xs_next(state)
        piece.append(97 + (state % 26))
        for _k in range(5):
            state = xs_next(state)
            piece.append(48 + (state % 10))
        b.appendPiece(piece)
        if (p + 1) % SNAP_EVERY == 0:
            snapshot = b.toCodes()
            snap_len = len(snapshot)
            total = (total * 31 + (snap_len % MOD)) % MOD
            total = (total * 31 + fold_range(snapshot, snap_len - 16, snap_len)) % MOD

    final_len = len(b.toCodes())
    total = (total * 31 + (final_len % MOD)) % MOD
    total = (total * 31 + fold_range(b.toCodes(), 0, final_len)) % MOD

    # Concat phase: regenerate the same stream from the seed and
    # rebuild its first CONCAT_PIECES pieces by hand copying into a
    # fresh array each step.
    state = SEED
    s = []
    for _q in range(CONCAT_PIECES):
        piece = []
        state = xs_next(state)
        piece.append(97 + (state % 26))
        for _k in range(5):
            state = xs_next(state)
            piece.append(48 + (state % 10))
        t = []
        for code in s:
            t.append(code)
        for code in piece:
            t.append(code)
        s = t

    concat_len = len(s)
    total = (total * 31 + (concat_len % MOD)) % MOD
    total = (total * 31 + fold_range(s, 0, concat_len)) % MOD

    print(final_len)
    print(total)


if __name__ == "__main__":
    main()
