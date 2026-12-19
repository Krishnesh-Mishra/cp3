"""Byte windows over two 4 MiB mutable buffers. All offsets are valid."""
N = 4 * 1024 * 1024


def main():
    a, b = bytearray(N), bytearray(N)
    for i in range(0, N, 127):
        a[i] = 1 + (i // 127) % 251
    for i in range(0, N, 131):
        b[i] = 1 + (i // 131) % 249

    av, bv = memoryview(a), memoryview(b)
    for k in range(512):
        width = (256 + (29*k % 1024)) * 1024
        pos = 37*k % 4096
        step = 1 + (k * 911 % 65536)
        flavor = k % 4
        if flavor == 0:
            av[pos+step:pos+step+width] = av[pos:pos+width]
        elif flavor == 1:
            bv[pos:pos+width] = bv[pos+step:pos+step+width]
        elif flavor == 2:
            av[N//2+pos:N//2+pos+width] = av[pos:pos+width]
        else:
            bv[pos:pos+width] = av[N//2+pos:N//2+pos+width]
        a[(k*65537) % N] = 1 + k % 251
        b[(k*32771) % N] = 1 + (3*k) % 249
    print(sum((1+i % 251)*x for i, x in enumerate(a)))
    print(sum((1+i % 251)*x for i, x in enumerate(b)))


if __name__ == "__main__":
    main()
