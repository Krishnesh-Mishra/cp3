#include <cstdint>
#include <iostream>
#include <vector>

const std::int64_t N = 11;
const std::int64_t MOD = 65521;

int main() {
    std::vector<std::int64_t> perm(N);
    for (std::int64_t i = 0; i < N; ++i) {
        perm[i] = i + 1;
    }
    std::vector<std::int64_t> temp(N);
    std::vector<std::int64_t> count(N + 1);
    for (std::int64_t m = 1; m <= N; ++m) {
        count[m] = m;
    }
    std::int64_t fact = 1;
    for (std::int64_t i = 2; i <= N; ++i) {
        fact *= i;
    }
    std::int64_t max_flips = 0;
    std::int64_t total = 0;
    for (std::int64_t p = 0; p < fact; ++p) {
        for (std::int64_t i = 0; i < N; ++i) {
            temp[i] = perm[i];
        }
        std::int64_t flips = 0;
        while (temp[0] != 1) {
            std::int64_t k = temp[0];
            std::int64_t lo = 0;
            std::int64_t hi = k - 1;
            while (lo < hi) {
                std::int64_t t = temp[lo];
                temp[lo] = temp[hi];
                temp[hi] = t;
                ++lo;
                --hi;
            }
            ++flips;
        }
        if (flips > max_flips) {
            max_flips = flips;
        }
        if (p % 2 == 0) {
            total = (total * 31 + flips) % MOD;
        } else {
            total = ((total * 31 - flips) % MOD + MOD) % MOD;
        }
        if (p + 1 < fact) {
            std::int64_t m = 2;
            while (m <= N) {
                std::int64_t first = perm[0];
                for (std::int64_t j = 0; j < m - 1; ++j) {
                    perm[j] = perm[j + 1];
                }
                perm[m - 1] = first;
                if (count[m] > 1) {
                    count[m]--;
                    break;
                }
                count[m] = m;
                ++m;
            }
        }
    }
    std::cout << max_flips << '\n' << total << '\n';
}
