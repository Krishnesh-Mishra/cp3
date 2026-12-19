import sys
n = int(sys.argv[1])
perm, rotations = list(range(1,n+1)), list(range(n+1))
sign, checksum, maximum = 1, 0, 0
while True:
    scratch, flips = perm.copy(), 0
    while scratch[0] != 1:
        high = scratch[0]
        scratch[:high] = scratch[:high][::-1]
        flips += 1
    maximum = max(maximum, flips)
    checksum += sign*flips
    sign = -sign
    width = 2
    while width <= n:
        perm[:width] = perm[1:width] + perm[:1]
        rotations[width] -= 1
        if rotations[width] > 0:
            break
        rotations[width] = width
        width += 1
    if width > n:
        break
print(checksum)
print(f"Pfannkuchen({n}) = {maximum}")
