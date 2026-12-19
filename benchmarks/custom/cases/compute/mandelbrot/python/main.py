"""mandelbrot (python entry) -- 600x600 Mandelbrot escape-time grid folded per row."""

SIZE = 600
MAX_ITER = 50
MOD = 65521


def main():
    total = 0
    for y in range(SIZE):
        ci = (2.0 * y / SIZE) - 1.0
        row_inside = 0
        for x in range(SIZE):
            cr = (1.5 * x / SIZE) - 1.5
            zr = 0.0
            zi = 0.0
            iter = 0
            while iter < MAX_ITER and zr * zr + zi * zi <= 4.0:
                tmp = zr
                zr = zr * zr - zi * zi + cr
                zi = 2.0 * tmp * zi + ci
                iter += 1
            if iter == MAX_ITER:
                row_inside += 1
        total = (total * 31 + (row_inside % MOD)) % MOD
    print(SIZE)
    print(total)


if __name__ == "__main__":
    main()
