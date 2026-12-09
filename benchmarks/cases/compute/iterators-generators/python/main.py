# iterators-generators (python entry) -- three hand-written iterator objects
# consumed by explicit while (hasNext()) loops: an array iterator, a
# Fibonacci generator-style iterator, and a range iterator. Same workload,
# protocol and output as every other entry (expected lines in the README).
#
# Run: python main.py

N = 500000
FIB_COUNT = 100000
RANGE_STEP = 7
RANGE_END = 1000000
MOD = 65521
FIB_MOD = 1000003

MASK64 = 0xFFFFFFFFFFFFFFFF


def xs_next(x):
    x ^= (x << 13) & MASK64
    x ^= x >> 7
    x ^= (x << 17) & MASK64
    return x & MASK64


class ArrayIter:
    def __init__(self, arr, index, limit):
        self.arr = arr
        self.index = index
        self.limit = limit

    def hasNext(self):
        return self.index < self.limit

    def next(self):
        v = self.arr[self.index]
        self.index += 1
        return v


class FibIter:
    def __init__(self, a, b, left):
        self.a = a
        self.b = b
        self.left = left

    def hasNext(self):
        return self.left > 0

    def next(self):
        v = self.a
        na = self.b
        nb = (self.a + self.b) % FIB_MOD
        self.a = na
        self.b = nb
        self.left -= 1
        return v


class RangeIter:
    def __init__(self, cur, step, end):
        self.cur = cur
        self.step = step
        self.end = end

    def hasNext(self):
        return self.cur < self.end

    def next(self):
        v = self.cur
        self.cur += self.step
        return v


def main():
    r = 12345
    arr = []
    for _i in range(N):
        r = xs_next(r)
        arr.append(r % 100000)

    consumed = 0
    total = 0

    array_iter = ArrayIter(arr, 0, N)
    while array_iter.hasNext():
        v = array_iter.next()
        consumed += 1
        total = (total * 31 + (v % MOD)) % MOD

    fib_iter = FibIter(0, 1, FIB_COUNT)
    while fib_iter.hasNext():
        v = fib_iter.next()
        consumed += 1
        total = (total * 31 + (v % MOD)) % MOD

    range_iter = RangeIter(0, RANGE_STEP, RANGE_END)
    while range_iter.hasNext():
        v = range_iter.next()
        consumed += 1
        total = (total * 31 + (v % MOD)) % MOD

    print(consumed)
    print(total)


if __name__ == "__main__":
    main()
