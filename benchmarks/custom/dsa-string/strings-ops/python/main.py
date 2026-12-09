WORDS = 20000
MOD = 65521
MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK64
    x ^= x >> 7
    x ^= (x << 17) & MASK64
    return x & MASK64


# Uniform representation: the text is a code array (one int code per
# character), built word by word with a single space code 32 between
# words. No string is ever materialised; split/join/replace/indexOf
# below are hand-written loops over these code arrays.
def build():
    r = 12345
    text = []
    for w in range(WORDS):
        if w > 0:
            text.append(32)
        r = xs_next(r)
        length = 3 + (r % 8)
        for _j in range(length):
            r = xs_next(r)
            text.append(97 + (r % 26))
    return text


def main():
    text = build()
    total = 0

    # split: hand scan on space code 32; parts are the maximal runs
    # between spaces (single spaces, so no empty parts). Record each
    # part's start/length and fold len, first code, last code.
    starts = []
    lens = []
    n = len(text)
    i = 0
    while i < n:
        if text[i] == 32:
            i += 1
            continue
        start = i
        while i < n and text[i] != 32:
            i += 1
        ln = i - start
        starts.append(start)
        lens.append(ln)
        total = (total * 31 + ln) % MOD
        total = (total * 31 + text[start]) % MOD
        total = (total * 31 + text[start + ln - 1]) % MOD
    parts = len(starts)

    # join: hand copy of the parts into a new code array with '-'
    # code 45 between parts; fold the joined length, then every code.
    joined = []
    for p in range(parts):
        if p > 0:
            joined.append(45)
        for k in range(lens[p]):
            joined.append(text[starts[p] + k])
    total = (total * 31 + len(joined)) % MOD
    for c in joined:
        total = (total * 31 + c) % MOD

    # indexOf on the ORIGINAL text array: hand search for the pattern
    # codes [116, 104, 101] ("the"), counting overlapping occurrences.
    # Fold the first index (-1 folds as 0), then the count.
    first = -1
    count = 0
    i = 0
    while i + 3 <= n:
        if text[i] == 116 and text[i + 1] == 104 and text[i + 2] == 101:
            if first == -1:
                first = i
            count += 1
        i += 1
    total = (total * 31 + (first if first >= 0 else 0)) % MOD
    total = (total * 31 + count) % MOD

    # replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
    # array in place, counting replacements; fold the count, then roll
    # every code of the replaced array into the total.
    repl = 0
    for j in range(len(joined)):
        if joined[j] == 101:
            joined[j] = 69
            repl += 1
    total = (total * 31 + repl) % MOD
    for c in joined:
        total = (total * 31 + c) % MOD

    print(parts)
    print(total)


if __name__ == "__main__":
    main()
