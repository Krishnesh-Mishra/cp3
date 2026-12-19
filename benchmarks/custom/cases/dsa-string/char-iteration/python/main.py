LEN = 1000000
MOD = 65521

MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK64
    x ^= x >> 7
    x ^= (x << 17) & MASK64
    return x & MASK64


class CharIter:
    def __init__(self, arr, index):
        self.arr = arr
        self.index = index

    def hasNext(self):
        return self.index < len(self.arr)

    def next(self):
        v = self.arr[self.index]
        self.index += 1
        return v


def main():
    r = 97531
    codes = []
    i = 0
    while i < LEN:
        r = xs_next(r)
        codes.append(97 + (r % 26))
        i += 1

    total = 0
    vowels = 0

    # Style 1: index loop.
    i = 0
    while i < LEN:
        code = codes[i]
        total = (total * 31 + code) % MOD
        if code == 97 or code == 101 or code == 105 or code == 111 or code == 117:
            vowels += 1
        i += 1
    total = (total * 31 + vowels) % MOD

    # Style 2: iterator object.
    vowels = 0
    char_iter = CharIter(codes, 0)
    while char_iter.hasNext():
        code = char_iter.next()
        total = (total * 31 + code) % MOD
        if code == 97 or code == 101 or code == 105 or code == 111 or code == 117:
            vowels += 1
    total = (total * 31 + vowels) % MOD

    # Style 3: reverse index loop.
    vowels = 0
    i = LEN - 1
    while i >= 0:
        code = codes[i]
        total = (total * 31 + code) % MOD
        if code == 97 or code == 101 or code == 105 or code == 111 or code == 117:
            vowels += 1
        i -= 1
    total = (total * 31 + vowels) % MOD

    print(LEN)
    print(total)


if __name__ == "__main__":
    main()
