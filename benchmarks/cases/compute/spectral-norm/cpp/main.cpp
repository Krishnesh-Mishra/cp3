// spectral-norm (cpp entry) -- power iteration for the largest singular value.
// Flat double arrays; A(i, j) is evaluated on the fly in the inner loops.

#include <cstdint>
#include <cmath>
#include <iostream>
#include <vector>

static constexpr std::int64_t N = 400;
static constexpr std::int64_t ITERS = 10;
static constexpr std::int64_t MOD = 65521;

static double A(std::int64_t i, std::int64_t j) {
    const std::int64_t den = (((i + j) * (i + j + 1)) / 2) + i + 1;
    return 1.0 / static_cast<double>(den);
}

int main() {
    std::vector<double> u(static_cast<std::size_t>(N), 1.0);
    std::vector<double> v(static_cast<std::size_t>(N), 0.0);

    for (std::int64_t it = 0; it < ITERS; ++it) {
        for (std::int64_t i = 0; i < N; ++i) {
            double s = 0.0;
            for (std::int64_t j = 0; j < N; ++j) {
                s += A(j, i) * u[static_cast<std::size_t>(j)];
            }
            v[static_cast<std::size_t>(i)] = s;
        }
        for (std::int64_t i = 0; i < N; ++i) {
            double s = 0.0;
            for (std::int64_t j = 0; j < N; ++j) {
                s += A(i, j) * v[static_cast<std::size_t>(j)];
            }
            u[static_cast<std::size_t>(i)] = s;
        }
    }

    double ss = 0.0;
    for (std::int64_t i = 0; i < N; ++i) {
        ss += u[static_cast<std::size_t>(i)] * u[static_cast<std::size_t>(i)];
    }
    const double norm = std::sqrt(ss);

    std::int64_t total = 0;
    const std::int64_t q = static_cast<std::int64_t>(norm * 1e12);
    total = (total * 31 + (q % MOD)) % MOD;
    for (std::int64_t i = 0; i < N; ++i) {
        const std::int64_t t =
            static_cast<std::int64_t>(std::abs(u[static_cast<std::size_t>(i)]) * 1e9) % MOD;
        total = (total * 31 + t) % MOD;
    }

    std::cout << N << '\n' << total << '\n';
    return 0;
}
