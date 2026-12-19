LEN = 200000
MOD = 65521
MASK = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def main():
    # Generate LEN codes 0..7 from the xorshift64 stream seeded with
    # 2718: the base code is next % 4 (a, c, g, t), and every 1000th
    # position draws again and overrides with 4 + (next % 4)
    # (b, d, h, v).
    codes = [0] * LEN
    state = 2718
    for pos in range(LEN):
        state = xs_next(state)
        code = state % 4
        if pos % 1000 == 999:
            state = xs_next(state)
            code = 4 + (state % 4)
        codes[pos] = code

    total = 0

    # Phase 1: count each code 0..7 over the text and fold the counts.
    counts = [0] * 8
    for i in range(LEN):
        code = codes[i]
        counts[code] = counts[code] + 1
    for c in range(8):
        total = (total * 31 + (counts[c] % MOD)) % MOD

    # Phase 2: hand-filter, keeping only codes 0..3 and dropping
    # 4..7; fold each kept code in order, then the drop count.
    filtered = []
    replacements = 0
    for j in range(LEN):
        code = codes[j]
        if code >= 0 and code <= 3:
            filtered.append(code)
        else:
            replacements = replacements + 1
    for k in range(len(filtered)):
        total = (total * 31 + filtered[k]) % MOD
    total = (total * 31 + replacements) % MOD

    # Phase 3: recount codes 0..3 over the filtered array and fold.
    recount = [0] * 4
    for m in range(len(filtered)):
        code = filtered[m]
        recount[code] = recount[code] + 1
    for r in range(4):
        total = (total * 31 + (recount[r] % MOD)) % MOD

    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
