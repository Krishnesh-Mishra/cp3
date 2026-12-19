"""Independent integer reference; C library is not loaded."""
samples = clipped = digest = 0
for r in range(2048):
    n = (64, 257, 1024)[r % 3]
    samples += n
    for i in range(n):
        raw = (((r*71 + i*311) % 65536) - 32768) * 385 - 911
        x = raw // 256 if raw >= 0 else -((-raw)//256)
        clipped += int(not -32768 <= x <= 32767)
        x = max(-32768, min(32767, x))
        digest = (digest*131 + x + 32768) % 1000003
print(samples, clipped, digest)
