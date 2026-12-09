N = 200_000
MOD = 65_521
MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK64
    y ^= y >> 7
    y ^= (y << 17) & MASK64
    return y & MASK64


def generate():
    arr = [0] * N
    r = 12345
    for i in range(N):
        r = xs_next(r)
        arr[i] = r % 1_000_000
    return arr


def sort_range(arr, tmp, lo, hi, cmp):
    if hi - lo <= 1:
        return
    mid = (lo + hi) // 2
    sort_range(arr, tmp, lo, mid, cmp)
    sort_range(arr, tmp, mid, hi, cmp)
    i = lo
    j = mid
    k = lo
    while i < mid and j < hi:
        if cmp(arr[i], arr[j]):
            tmp[k] = arr[i]
            i += 1
        else:
            tmp[k] = arr[j]
            j += 1
        k += 1
    while i < mid:
        tmp[k] = arr[i]
        i += 1
        k += 1
    while j < hi:
        tmp[k] = arr[j]
        j += 1
        k += 1
    p = lo
    while p < hi:
        arr[p] = tmp[p]
        p += 1


def sort_with_comparator(arr, cmp):
    tmp = [0] * N
    sort_range(arr, tmp, 0, N, cmp)


def fold(arr, total):
    for i in range(N):
        total = (total * 31 + arr[i]) % MOD
    return total


def main():
    total = 0
    arr = generate()
    sort_with_comparator(arr, lambda a, b: a < b)
    total = fold(arr, total)
    arr = generate()
    sort_with_comparator(arr, lambda a, b: a > b)
    total = fold(arr, total)
    print(N)
    print(total)


if __name__ == "__main__":
    main()
