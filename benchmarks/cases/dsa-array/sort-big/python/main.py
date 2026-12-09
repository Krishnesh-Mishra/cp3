INT_N = 1000000
STRING_N = 100000
OBJECT_N = 200000
STRING_LEN = 8
MOD = 65521
MASK = (1 << 64) - 1


class Item:
    def __init__(self, key, tag):
        self.key = key
        self.tag = tag


def xs_next(x):
    y = x
    y ^= (y << 13) & MASK
    y ^= y >> 7
    y ^= (y << 17) & MASK
    return y & MASK


def compare_str(a, b):
    n = len(a)
    if len(b) < n:
        n = len(b)
    i = 0
    while i < n:
        ca = ord(a[i])
        cb = ord(b[i])
        if ca != cb:
            if ca < cb:
                return -1
            return 1
        i += 1
    if len(a) < len(b):
        return -1
    if len(a) > len(b):
        return 1
    return 0


def sort_ints(a, aux):
    n = len(a)
    width = 1
    while width < n:
        lo = 0
        while lo < n:
            mid = lo + width
            if mid > n:
                mid = n
            hi = lo + 2 * width
            if hi > n:
                hi = n
            if mid < hi:
                i = lo
                j = mid
                k = lo
                while i < mid and j < hi:
                    if a[i] <= a[j]:
                        aux[k] = a[i]
                        i += 1
                    else:
                        aux[k] = a[j]
                        j += 1
                    k += 1
                while i < mid:
                    aux[k] = a[i]
                    i += 1
                    k += 1
                while j < hi:
                    aux[k] = a[j]
                    j += 1
                    k += 1
                p = lo
                while p < hi:
                    a[p] = aux[p]
                    p += 1
            lo += 2 * width
        width *= 2


def sort_strings(a, aux):
    n = len(a)
    width = 1
    while width < n:
        lo = 0
        while lo < n:
            mid = lo + width
            if mid > n:
                mid = n
            hi = lo + 2 * width
            if hi > n:
                hi = n
            if mid < hi:
                i = lo
                j = mid
                k = lo
                while i < mid and j < hi:
                    if compare_str(a[i], a[j]) <= 0:
                        aux[k] = a[i]
                        i += 1
                    else:
                        aux[k] = a[j]
                        j += 1
                    k += 1
                while i < mid:
                    aux[k] = a[i]
                    i += 1
                    k += 1
                while j < hi:
                    aux[k] = a[j]
                    j += 1
                    k += 1
                p = lo
                while p < hi:
                    a[p] = aux[p]
                    p += 1
            lo += 2 * width
        width *= 2


def sort_items(a, aux):
    n = len(a)
    width = 1
    while width < n:
        lo = 0
        while lo < n:
            mid = lo + width
            if mid > n:
                mid = n
            hi = lo + 2 * width
            if hi > n:
                hi = n
            if mid < hi:
                i = lo
                j = mid
                k = lo
                while i < mid and j < hi:
                    if a[i].key <= a[j].key:
                        aux[k] = a[i]
                        i += 1
                    else:
                        aux[k] = a[j]
                        j += 1
                    k += 1
                while i < mid:
                    aux[k] = a[i]
                    i += 1
                    k += 1
                while j < hi:
                    aux[k] = a[j]
                    j += 1
                    k += 1
                p = lo
                while p < hi:
                    a[p] = aux[p]
                    p += 1
            lo += 2 * width
        width *= 2


def main():
    r = 12345
    total = 0

    ints = [0] * INT_N
    i = 0
    while i < INT_N:
        r = xs_next(r)
        ints[i] = r % 1000000
        i += 1
    sort_ints(ints, [0] * INT_N)
    for v in ints:
        total = (total * 31 + (v % MOD)) % MOD

    strings = [""] * STRING_N
    i = 0
    while i < STRING_N:
        s = ""
        j = 0
        while j < STRING_LEN:
            r = xs_next(r)
            s += chr(97 + (r % 26))
            j += 1
        strings[i] = s
        i += 1
    sort_strings(strings, [""] * STRING_N)
    for s in strings:
        j = 0
        while j < len(s):
            total = (total * 31 + ord(s[j])) % MOD
            j += 1

    items = []
    i = 0
    while i < OBJECT_N:
        r = xs_next(r)
        items.append(Item(r % 100000, i))
        i += 1
    sort_items(items, [Item(0, 0) for _ in range(OBJECT_N)])
    for item in items:
        total = (total * 31 + (item.tag % MOD)) % MOD

    print(INT_N)
    print(total)


if __name__ == "__main__":
    main()
