"""spectral-norm (python entry) -- power iteration for the largest singular value.
Flat array('d') arrays; A(i, j) is evaluated on the fly in the inner loops.
"""

import math
from array import array

N = 400
ITERS = 10
MOD = 65521


def A(i, j):
    den = ((i + j) * (i + j + 1)) // 2 + i + 1
    return 1.0 / float(den)


def main():
    u = array("d", [1.0]) * N
    v = array("d", [0.0]) * N

    for _it in range(ITERS):
        for i in range(N):
            s = 0.0
            for j in range(N):
                s += A(j, i) * u[j]
            v[i] = s
        for i in range(N):
            s = 0.0
            for j in range(N):
                s += A(i, j) * v[j]
            u[i] = s

    ss = 0.0
    for i in range(N):
        ss += u[i] * u[i]
    norm = math.sqrt(ss)

    total = 0
    q = int(norm * 1e12)
    total = (total * 31 + (q % MOD)) % MOD
    for i in range(N):
        t = int(abs(u[i]) * 1e9) % MOD
        total = (total * 31 + t) % MOD

    print(N)
    print(total)


if __name__ == "__main__":
    main()
