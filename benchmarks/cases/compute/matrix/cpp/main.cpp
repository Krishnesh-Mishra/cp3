// matrix (cpp entry) -- naive i-j-k matrix multiply and transpose.
// Flat int64_t arrays in row-major order (index i * N + j).

#include <cstdint>
#include <iostream>
#include <vector>

static constexpr std::int64_t N = 128;
static constexpr std::int64_t NN = N * N;
static constexpr std::int64_t MOD = 65521;

int main() {
    std::vector<std::int64_t> a(static_cast<std::size_t>(NN), 0);
    std::vector<std::int64_t> b(static_cast<std::size_t>(NN), 0);
    std::vector<std::int64_t> c(static_cast<std::size_t>(NN), 0);
    std::vector<std::int64_t> ct(static_cast<std::size_t>(NN), 0);

    for (std::int64_t i = 0; i < N; ++i) {
        for (std::int64_t j = 0; j < N; ++j) {
            a[i * N + j] = ((i * 31 + j * 7 + 3) % 10007) - 5000;
            b[i * N + j] = ((i * 17 + j * 13 + 11) % 10007) - 5000;
        }
    }

    for (std::int64_t i = 0; i < N; ++i) {
        for (std::int64_t j = 0; j < N; ++j) {
            for (std::int64_t k = 0; k < N; ++k) {
                c[i * N + j] += a[i * N + k] * b[k * N + j];
            }
        }
    }

    std::int64_t total = 0;
    for (std::int64_t idx = 0; idx < NN; ++idx) {
        const std::int64_t v = ((c[idx] % MOD) + MOD) % MOD;
        total = (total * 31 + v) % MOD;
    }

    for (std::int64_t i = 0; i < N; ++i) {
        for (std::int64_t j = 0; j < N; ++j) {
            ct[j * N + i] = c[i * N + j];
        }
    }

    for (std::int64_t idx = 0; idx < NN; ++idx) {
        const std::int64_t v = ((ct[idx] % MOD) + MOD) % MOD;
        total = (total * 31 + v) % MOD;
    }

    std::cout << N << '\n' << total << '\n';
    return 0;
}
