"""refcount-churn (python entry) -- ZERO allocation inside the hot loop:
1024 preallocated objects and a 4096-slot ring of object references;
8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
(overwriting drops the previous reference) -> fold read. CPython references
ARE reference-counted (incref/decref on every pass/store/drop, plus a cyclic
GC), so Python belongs on the refcount side of this measurement, unlike the
tracing-GC entries (Go/JS/Java). One checksum at the end.

Run:   python main.py

Same workload and same output in every language entry (expected value in
the task README). The pool and ring are fully preallocated; the loop body
creates no objects, arrays or collections in any entry. Plain objects, no
__slots__: slot-free instances are the honest CPython object cost here.
"""

POOL = 1024
RING = 4096
ITER = 8000000
MOD = 1000000007
MASK32 = 4294967295


class Obj:
    def __init__(self, id, val):
        self.id = id
        self.val = val


def f1(o):
    return o


def f2(o):
    return o


def f3(o):
    return o


def main():
    pool = []
    for i in range(POOL):
        pool.append(Obj(i, (i * 1103515245 + 12345) % 1000003))
    ring = [None] * RING

    state = 123456789
    total = 0
    for it in range(ITER):
        state ^= (state << 13) & MASK32
        state &= MASK32
        state ^= state >> 17
        state ^= (state << 5) & MASK32
        state &= MASK32
        obj = f3(f2(f1(pool[state % 1024])))
        ring[it % RING] = obj
        total = (total + obj.val) % MOD
        if it % 1024 == 0:
            temp = obj
            temp = None
    print(total)


if __name__ == "__main__":
    main()
