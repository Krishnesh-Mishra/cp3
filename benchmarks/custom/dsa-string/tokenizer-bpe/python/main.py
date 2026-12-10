TEXT_BYTES = 300000
MERGES = 64
MOD = 1000003
MASK = 0xFFFFFFFF

WORDS = [
    "time", "year", "work", "home", "over", "under", "river", "stone",
    "forest", "mountain", "garden", "silver", "golden", "winter",
    "summer", "spring", "autumn", "morning", "evening", "window",
    "village", "planet", "harbor", "meadow", "breeze", "cloud", "storm",
    "thunder", "lightning", "rainbow", "sunshine", "moonlight",
    "starlight", "firefly", "butterfly", "dragonfly", "ladybug",
    "grasshopper", "caterpillar", "honeybee", "dragon", "phoenix",
    "unicorn", "griffin", "wizard", "knight", "warrior", "healer",
    "archer", "rogue", "bard", "monk", "priest", "temple", "castle",
    "tower", "bridge", "tunnel", "canyon", "valley", "desert", "oasis",
    "island", "lagoon",
]


def main():
    # Text: LCG32 seed 4242; append WORDS[next() % 64] + " " until the
    # byte length reaches TEXT_BYTES (the final word may overshoot).
    state = 4242
    text = []
    while len(text) < TEXT_BYTES:
        state = (state * 1664525 + 1013904223) & MASK
        for ch in WORDS[state % 64]:
            text.append(ord(ch))
        text.append(32)

    # Fixed merge table (see README for why the pair formula differs from
    # the naive next() % (256 + r) draw): LCG32 seed 777 picks a word,
    # then a position inside it; the pair is the two bytes at that
    # position. Rank r creates token id 256 + r.
    state = 777
    pair_a = []
    pair_b = []
    for _r in range(MERGES):
        state = (state * 1664525 + 1013904223) & MASK
        word = WORDS[state % 64]
        state = (state * 1664525 + 1013904223) & MASK
        pos = state % (len(word) - 1)
        pair_a.append(ord(word[pos]))
        pair_b.append(ord(word[pos + 1]))

    # Encode: token ids start as the text bytes; one left-to-right pass
    # per rank merges every non-overlapping occurrence of the pair.
    toks = list(text)
    merged_total = 0
    for r in range(MERGES):
        a = pair_a[r]
        b = pair_b[r]
        new_id = 256 + r
        out = []
        i = 0
        n = len(toks)
        while i < n:
            if i + 1 < n and toks[i] == a and toks[i + 1] == b:
                out.append(new_id)
                i += 2
                merged_total += 1
            else:
                out.append(toks[i])
                i += 1
        toks = out

    # Fold the encoded ids.
    h = 0
    for tok in toks:
        h = (h * 31 + tok) % MOD

    # Decode by iterative expansion over an explicit stack, then fold
    # both byte sequences and compare them (and the bytes themselves).
    decoded = []
    stack = [0] * (2 * len(toks) + 64)
    sp = 0
    for tok in toks:
        stack[sp] = tok
        sp += 1
        while sp > 0:
            sp -= 1
            x = stack[sp]
            if x < 256:
                decoded.append(x)
            else:
                stack[sp] = pair_b[x - 256]
                sp += 1
                stack[sp] = pair_a[x - 256]
                sp += 1

    decoded_match = 1
    h_text = 0
    h_decoded = 0
    if len(decoded) != len(text):
        decoded_match = 0
    else:
        for i in range(len(text)):
            h_text = (h_text * 31 + text[i]) % MOD
            h_decoded = (h_decoded * 31 + decoded[i]) % MOD
            if text[i] != decoded[i]:
                decoded_match = 0
        if h_text != h_decoded:
            decoded_match = 0

    print(len(toks))
    print(h)
    print(merged_total)
    print(decoded_match)


if __name__ == "__main__":
    main()
