"""hash-string-int (python entry) -- one hand-written open-addressing table
(parallel lists, linear probing) exercised with integer keys, then reset and
exercised with string keys. No built-in associative/set table is used; u64 arithmetic is
masked back to 64 bits after every operation that can overflow.

Run:   python main.py

Expected output: 181169 then 34992.
"""

CAP = 524288
CAPMASK = CAP - 1
INT_OPS = 200000
STR_OPS = 100000
MOD = 65521

MASK = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15
MUL1 = 0xBF58476D1CE4E5B9
MUL2 = 0x94D049BB133111EB
FNV_OFFSET = 14695981039346656037
FNV_PRIME = 1099511628211

used = [0] * CAP
key_int = [0] * CAP
key_hash = [0] * CAP
val = [0] * CAP
str_arr = [""] * CAP


def xs_next(x):
    x ^= (x << 13) & MASK
    x ^= x >> 7
    x ^= (x << 17) & MASK
    return x & MASK


def hash_int(key):
    z = (key + GOLDEN) & MASK
    z = ((z ^ (z >> 30)) * MUL1) & MASK
    z = ((z ^ (z >> 27)) * MUL2) & MASK
    return z ^ (z >> 31)


def hash_string(s):
    h = FNV_OFFSET
    for ch in s:
        h = ((h ^ (ord(ch) - 97)) * FNV_PRIME) & MASK
    return h


def put_int(key, value):
    h = hash_int(key)
    idx = h & CAPMASK
    while used[idx] != 0:
        if key_hash[idx] == h and key_int[idx] == key:
            val[idx] = value
            return 0
        idx = (idx + 1) & CAPMASK
    used[idx] = 1
    key_int[idx] = key
    key_hash[idx] = h
    val[idx] = value
    return 1


def get_int(key):
    h = hash_int(key)
    idx = h & CAPMASK
    while used[idx] != 0:
        if key_hash[idx] == h and key_int[idx] == key:
            return val[idx]
        idx = (idx + 1) & CAPMASK
    return -1


def put_string(s, value):
    h = hash_string(s)
    idx = h & CAPMASK
    while used[idx] != 0:
        if key_hash[idx] == h and str_arr[idx] == s:
            val[idx] = value
            return 0
        idx = (idx + 1) & CAPMASK
    used[idx] = 1
    key_hash[idx] = h
    str_arr[idx] = s
    val[idx] = value
    return 1


def get_string(s):
    h = hash_string(s)
    idx = h & CAPMASK
    while used[idx] != 0:
        if key_hash[idx] == h and str_arr[idx] == s:
            return val[idx]
        idx = (idx + 1) & CAPMASK
    return -1


def main():
    r = 12345
    distinct_int = 0
    total = 0
    for _ in range(INT_OPS):
        r = xs_next(r)
        key = r % 1000000
        distinct_int += put_int(key, key * 3 + 1)
    r = 12345
    for _ in range(INT_OPS):
        r = xs_next(r)
        key = r % 1000000
        found = get_int(key)
        fv = 0 if found < 0 else found
        total = (total * 31 + (fv % MOD)) % MOD
    total = (total * 31 + distinct_int) % MOD

    for i in range(CAP):
        used[i] = 0
    distinct_string = 0
    r = 12345
    for _ in range(STR_OPS):
        s = ""
        first = 0
        last = 0
        for j in range(8):
            r = xs_next(r)
            c = r % 26
            if j == 0:
                first = c
            if j == 7:
                last = c
            s += chr(97 + c)
        distinct_string += put_string(s, first * 100 + last)
    r = 12345
    for _ in range(STR_OPS):
        s = ""
        for _j in range(8):
            r = xs_next(r)
            s += chr(97 + (r % 26))
        found = get_string(s)
        fv = 0 if found < 0 else found
        total = (total * 31 + (fv % MOD)) % MOD
    total = (total * 31 + distinct_string) % MOD

    print(distinct_int)
    print(total)


if __name__ == "__main__":
    main()
