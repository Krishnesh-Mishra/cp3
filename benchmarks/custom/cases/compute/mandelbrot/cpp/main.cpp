// mandelbrot (cpp entry) -- 600x600 Mandelbrot escape-time grid folded per row.

#include <cstdint>
#include <iostream>

static constexpr std::int64_t SIZE = 600;
static constexpr std::int64_t MAX_ITER = 50;
static constexpr std::int64_t MOD = 65521;

int main() {
    std::int64_t total = 0;
    for (std::int64_t y = 0; y < SIZE; ++y) {
        const double ci = (2.0 * static_cast<double>(y) / static_cast<double>(SIZE)) - 1.0;
        std::int64_t rowInside = 0;
        for (std::int64_t x = 0; x < SIZE; ++x) {
            const double cr = (1.5 * static_cast<double>(x) / static_cast<double>(SIZE)) - 1.5;
            double zr = 0.0;
            double zi = 0.0;
            std::int64_t iter = 0;
            while (iter < MAX_ITER && zr * zr + zi * zi <= 4.0) {
                const double tmp = zr;
                zr = zr * zr - zi * zi + cr;
                zi = 2.0 * tmp * zi + ci;
                iter = iter + 1;
            }
            if (iter == MAX_ITER) {
                rowInside = rowInside + 1;
            }
        }
        total = (total * 31 + (rowInside % MOD)) % MOD;
    }
    std::cout << SIZE << '\n' << total << '\n';
    return 0;
}
