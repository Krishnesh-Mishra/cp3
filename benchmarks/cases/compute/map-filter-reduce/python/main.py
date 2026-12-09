N = 1_000_000
PASSES = 4
MOD = 65521
MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK64
    y ^= y >> 7
    y ^= (y << 17) & MASK64
    return y & MASK64


def map_arr(arr, f):
    out = []
    for x in arr:
        out.append(f(x))
    return out


def filter_arr(arr, pred):
    out = []
    for x in arr:
        if pred(x):
            out.append(x)
    return out


def reduce_arr(arr, init, f):
    acc = init
    for x in arr:
        acc = f(acc, x)
    return acc


def main():
    base = []
    r = 12345
    for _ in range(N):
        r = xs_next(r)
        base.append(r % 1000)

    total = 0
    for _pass in range(PASSES):
        mapped = map_arr(base, lambda x: x * 3 + 1)
        filtered = filter_arr(mapped, lambda x: (x % 7) < 3)
        reduced = reduce_arr(filtered, 0, lambda acc, x: (acc * 31 + x) % MOD)
        total = (total * 31 + reduced) % MOD
    print(N)
    print(total)


if __name__ == "__main__":
    main()
