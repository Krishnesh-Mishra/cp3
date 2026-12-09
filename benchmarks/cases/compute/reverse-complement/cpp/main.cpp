#include <cstdint>
#include <iostream>
#include <vector>

const std::int64_t LEN = 200000;
const std::int64_t MOD = 65521;

std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

int main() {
    std::uint64_t state = 31337;
    std::vector<std::int64_t> seq;
    seq.reserve(static_cast<std::size_t>(LEN));
    for (std::int64_t i = 0; i < LEN; ++i) {
        state = xs_next(state);
        seq.push_back(static_cast<std::int64_t>(state % 4));
    }

    std::vector<std::int64_t> counts(4, 0);
    std::int64_t total = 0;
    for (std::int64_t pos = LEN - 1; pos >= 0; --pos) {
        std::int64_t c = 3 - seq[static_cast<std::size_t>(pos)];
        total = (total * 31 + c) % MOD;
        counts[static_cast<std::size_t>(c)] += 1;
    }
    for (std::int64_t i = 0; i < 4; ++i) {
        total = (total * 31 + (counts[static_cast<std::size_t>(i)] % MOD)) % MOD;
    }

    std::cout << LEN << '\n' << total << '\n';
}
