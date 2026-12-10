"""zero-copy-buffer-slice (python entry) -- 5,000,000 memoryview slices of
length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.

Run:    python main.py

The view mechanism is memoryview: slices of a memoryview share the
underlying buffer (zero-copy pointer+length), whereas slicing bytes/bytearray
would copy. The contrast case (dsa-array/buffer-copy) creates a fresh owning
buffer per iteration; this case creates only views and reads three bytes.
"""

BIG = 8388608  # 8 MiB
VIEWS = 5000000
VIEW_LEN = 128
MOD = 1000000007


def main():
    buf = bytearray(BIG)
    for i in range(BIG):
        buf[i] = 32 + ((i * 31) % 95)
    data = memoryview(buf)

    state = 123456789
    total = 0
    for _ in range(VIEWS):
        state = (state * 1664525 + 1013904223) % 4294967296
        offset = state % (BIG - VIEW_LEN + 1)
        view = data[offset:offset + VIEW_LEN]
        n = len(view)
        total = (total + view[0] + view[n // 2] + view[n - 1]) % MOD

    print(VIEWS)
    print(total)


if __name__ == "__main__":
    main()
