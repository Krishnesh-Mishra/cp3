"""matrix (python entry) -- naive i-j-k matrix multiply and transpose.
Flat array('q') arrays in row-major order (index i * N + j).
"""

from array import array

N = 128
NN = N * N
MOD = 65521


def main():
    a = array("q", [0]) * NN
    b = array("q", [0]) * NN
    c = array("q", [0]) * NN
    ct = array("q", [0]) * NN

    for i in range(N):
        for j in range(N):
            a[i * N + j] = ((i * 31 + j * 7 + 3) % 10007) - 5000
            b[i * N + j] = ((i * 17 + j * 13 + 11) % 10007) - 5000

    for i in range(N):
        for j in range(N):
            for k in range(N):
                c[i * N + j] += a[i * N + k] * b[k * N + j]

    total = 0
    for idx in range(NN):
        v = ((c[idx] % MOD) + MOD) % MOD
        total = (total * 31 + v) % MOD

    for i in range(N):
        for j in range(N):
            ct[j * N + i] = c[i * N + j]

    for idx in range(NN):
        v = ((ct[idx] % MOD) + MOD) % MOD
        total = (total * 31 + v) % MOD

    print(N)
    print(total)


if __name__ == "__main__":
    main()
