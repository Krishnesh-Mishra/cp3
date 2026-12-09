LEN = 200_000
PASSES = 4
MOD = 65_521
MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK64
    y ^= y >> 7
    y ^= (y << 17) & MASK64
    return y & MASK64


def generate():
    codes = [0] * LEN
    r = 777777
    for i in range(LEN):
        r = xs_next(r)
        codes[i] = r % 256
    return codes


def upper(c):
    if 97 <= c <= 122:
        return c - 32
    elif 224 <= c <= 254 and c != 247:
        return c - 32
    elif c == 255:
        return 255
    else:
        return c


def fold_pass(codes, total0):
    total = total0
    changed = 0
    for i in range(LEN):
        c = codes[i]
        up = upper(c)
        if up != c:
            changed += 1
        total = (total * 31 + up) % MOD
    total = (total * 31 + changed) % MOD
    return total


def main():
    codes = generate()
    total = 0
    for _pass in range(PASSES):
        total = fold_pass(codes, total)
    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
