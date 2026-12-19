N = 5_000_000
MOD = 65521


def main():
    is_composite = [0] * (N + 1)
    is_composite[0] = 1
    is_composite[1] = 1
    # Odd-only marking below never touches even numbers, so every even
    # number from 4 up is composite and is marked up front.
    for i in range(4, N + 1, 2):
        is_composite[i] = 1
    i = 3
    while i * i <= N:
        if is_composite[i] == 0:
            for j in range(i * i, N + 1, 2 * i):
                is_composite[j] = 1
        i += 2
    pi = 0
    for k in range(2, N + 1):
        if is_composite[k] == 0:
            pi += 1
    total = 0
    for m in range(2, N + 1):
        if is_composite[m] == 0:
            total = (total * 31 + (m % MOD)) % MOD
    print(pi)
    print(total)


if __name__ == "__main__":
    main()
