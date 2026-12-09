// k-nucleotide (cpp entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written array indexed
// by the base-4 code of each k-mer; no std hash container is used.
//
// Build:  g++ -std=c++20 -O3 -o k-nucleotide.exe main.cpp
// Run:    k-nucleotide.exe
//
// Expected output: 200000 then 32755.

#include <cstdint>
#include <iostream>
#include <vector>

static const std::int64_t LEN = 200000;
static const std::int64_t MOD = 65521;

static std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

int main() {
    std::uint64_t r = 99991;
    std::vector<std::int64_t> seq(LEN, 0);
    for (std::int64_t i = 0; i < LEN; ++i) {
        r = xs_next(r);
        seq[i] = static_cast<std::int64_t>(r % 4ULL);
    }

    std::int64_t total = 0;
    for (std::int64_t k = 1; k <= 4; ++k) {
        std::int64_t size = 1;
        for (std::int64_t t0 = 0; t0 < k; ++t0) {
            size = size * 4;
        }
        std::vector<std::int64_t> counts(size, 0);
        for (std::int64_t pos = 0; pos <= LEN - k; ++pos) {
            std::int64_t idx = 0;
            for (std::int64_t t = 0; t < k; ++t) {
                idx = idx * 4 + seq[pos + t];
            }
            counts[idx] += 1;
        }
        std::int64_t maxIdx = 0;
        std::int64_t maxCount = 0;
        for (std::int64_t sIdx = 0; sIdx < size; ++sIdx) {
            if (counts[sIdx] > maxCount) {
                maxCount = counts[sIdx];
                maxIdx = sIdx;
            }
        }
        for (std::int64_t f = 0; f < size; ++f) {
            total = (total * 31 + (counts[f] % MOD)) % MOD;
        }
        total = (total * 31 + maxIdx) % MOD;
        total = (total * 31 + (maxCount % MOD)) % MOD;
    }

    std::cout << LEN << '\n' << total << '\n';
    return 0;
}
