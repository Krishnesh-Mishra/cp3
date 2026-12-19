SEG_LEN = 250000
MOD = 65521
MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK64
    x &= MASK64
    x ^= x >> 7
    x ^= (x << 17) & MASK64
    x &= MASK64
    return x


def main():
    state = 12345
    total = 0

    # Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
    one = []
    for _i in range(SEG_LEN):
        state = xs_next(state)
        one.append(state % 26)
    count_one = 0
    for i in range(SEG_LEN):
        total = (total * 31 + one[i]) % MOD
        count_one += 1

    # Segment THREE: 250000 residues repeating "acgtacgtac"
    # (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
    pattern = [0, 2, 6, 19, 0, 2, 6, 19, 0, 2]
    three = []
    for i in range(SEG_LEN):
        three.append(pattern[i % 10])
    count_three = 0
    for i in range(SEG_LEN):
        total = (total * 31 + three[i]) % MOD
        count_three += 1

    # Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
    # same stream (weights a=30, c=20, g=20, t=30).
    two = []
    for _i in range(SEG_LEN):
        state = xs_next(state)
        draw = state % 100
        if draw < 30:
            code = 0
        elif draw < 50:
            code = 2
        elif draw < 70:
            code = 6
        else:
            code = 19
        two.append(code)
    count_two = 0
    for i in range(SEG_LEN):
        total = (total * 31 + two[i]) % MOD
        count_two += 1

    print(count_one + count_three + count_two)
    print(total)


if __name__ == "__main__":
    main()
