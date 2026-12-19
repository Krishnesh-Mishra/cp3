import ctypes as c, sys
sdk = c.CDLL(sys.argv[1])
gain = sdk.pcm_gain
gain.argtypes = [c.POINTER(c.c_int), c.c_size_t, c.c_int, c.c_int]
gain.restype = c.c_uint
a = (c.c_int * 1026)()
view = c.cast(c.byref(a, c.sizeof(c.c_int)), c.POINTER(c.c_int))
samples = clipped = digest = 0
for r in range(2048):
    n = (64, 257, 1024)[r % 3]
    a[0], a[n + 1] = -919191, 818181
    for i in range(n):
        a[i + 1] = (r*71 + i*311) % 65536 - 32768
    clipped += gain(view, n, 385, -911)
    if (a[0], a[n+1]) != (-919191, 818181):
        raise RuntimeError("sentinel corruption")
    for i in range(n):
        digest = (digest*131 + a[i+1] + 32768) % 1000003
    samples += n
print(samples, clipped, digest)
