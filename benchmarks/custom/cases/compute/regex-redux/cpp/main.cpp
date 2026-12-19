#include <cstdint>
#include <iostream>
#include <vector>

const int LEN = 200000;
const std::int64_t MOD = 65521;

std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

int main() {
    // Generate LEN codes 0..7 from the xorshift64 stream seeded with
    // 2718: the base code is next % 4 (a, c, g, t), and every 1000th
    // position draws again and overrides with 4 + (next % 4)
    // (b, d, h, v).
    std::vector<std::int64_t> codes((std::size_t)LEN);
    std::uint64_t state = 2718;
    for (int pos = 0; pos < LEN; ++pos) {
        state = xs_next(state);
        std::int64_t code = (std::int64_t)(state % 4);
        if (pos % 1000 == 999) {
            state = xs_next(state);
            code = 4 + (std::int64_t)(state % 4);
        }
        codes[(std::size_t)pos] = code;
    }

    std::int64_t total = 0;

    // Phase 1: count each code 0..7 over the text and fold the counts.
    std::vector<std::int64_t> counts(8, 0);
    for (int i = 0; i < LEN; ++i) {
        std::int64_t code = codes[(std::size_t)i];
        counts[(std::size_t)code] = counts[(std::size_t)code] + 1;
    }
    for (int c = 0; c < 8; ++c) {
        total = (total * 31 + (counts[(std::size_t)c] % MOD)) % MOD;
    }

    // Phase 2: hand-filter, keeping only codes 0..3 and dropping
    // 4..7; fold each kept code in order, then the drop count.
    std::vector<std::int64_t> filtered;
    std::int64_t replacements = 0;
    for (int j = 0; j < LEN; ++j) {
        std::int64_t code = codes[(std::size_t)j];
        if (code >= 0 && code <= 3) {
            filtered.push_back(code);
        } else {
            replacements = replacements + 1;
        }
    }
    for (std::size_t k = 0; k < filtered.size(); ++k) {
        total = (total * 31 + filtered[k]) % MOD;
    }
    total = (total * 31 + replacements) % MOD;

    // Phase 3: recount codes 0..3 over the filtered array and fold.
    std::vector<std::int64_t> recount(4, 0);
    for (std::size_t m = 0; m < filtered.size(); ++m) {
        std::int64_t code = filtered[m];
        recount[(std::size_t)code] = recount[(std::size_t)code] + 1;
    }
    for (int r = 0; r < 4; ++r) {
        total = (total * 31 + (recount[(std::size_t)r] % MOD)) % MOD;
    }

    std::cout << LEN << '\n' << total << '\n';
}
