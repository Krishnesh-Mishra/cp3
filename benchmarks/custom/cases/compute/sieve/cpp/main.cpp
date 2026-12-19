#include <cstdint>
#include <iostream>
#include <vector>

const std::int64_t N = 5000000;
const std::int64_t MOD = 65521;

int main() {
    std::vector<std::int64_t> is_composite(N + 1, 0);
    is_composite[0] = 1;
    is_composite[1] = 1;
    // Odd-only marking below never touches even numbers, so every even
    // number from 4 up is composite and is marked up front.
    for (std::int64_t i = 4; i <= N; i += 2) {
        is_composite[i] = 1;
    }
    for (std::int64_t i = 3; i * i <= N; i += 2) {
        if (is_composite[i] == 0) {
            for (std::int64_t j = i * i; j <= N; j += 2 * i) {
                is_composite[j] = 1;
            }
        }
    }
    std::int64_t pi = 0;
    for (std::int64_t i = 2; i <= N; ++i) {
        if (is_composite[i] == 0) {
            ++pi;
        }
    }
    std::int64_t total = 0;
    for (std::int64_t i = 2; i <= N; ++i) {
        if (is_composite[i] == 0) {
            total = (total * 31 + (i % MOD)) % MOD;
        }
    }
    std::cout << pi << '\n' << total << '\n';
}
