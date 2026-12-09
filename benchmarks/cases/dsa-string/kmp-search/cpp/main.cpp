#include <cstdint>
#include <iostream>
#include <vector>

const int LEN = 500000;
const int PATLEN = 16;
const int MOD = 65521;

std::uint64_t xsNext(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

int main() {
    std::uint64_t r = 86420;
    std::vector<std::int32_t> text;
    text.reserve(LEN);
    for (int i = 0; i < LEN; ++i) {
        r = xsNext(r);
        text.push_back(static_cast<std::int32_t>(r % 4));
    }

    std::vector<std::int32_t> pattern;
    pattern.reserve(PATLEN);
    for (int p = 0; p < PATLEN; ++p) {
        r = xsNext(r);
        pattern.push_back(static_cast<std::int32_t>(r % 4));
    }

    const int plants[4] = {1000, 100000, 250000, 499000};
    for (int plant = 0; plant < 4; ++plant) {
        const int pos = plants[plant];
        for (int k = 0; k < PATLEN; ++k) {
            text[pos + k] = pattern[k];
        }
    }

    std::vector<std::int32_t> pi(PATLEN, 0);
    int pk = 0;
    for (int i = 1; i < PATLEN; ++i) {
        while (pk > 0 && pattern[pk] != pattern[i]) {
            pk = pi[pk - 1];
        }
        if (pattern[pk] == pattern[i]) ++pk;
        pi[i] = pk;
    }

    std::int32_t total = 0;
    for (int f = 0; f < PATLEN; ++f) {
        total = (total * 31 + pi[f]) % MOD;
    }

    std::int32_t count = 0;
    int j = 0;
    for (int i = 0; i < LEN; ++i) {
        while (j > 0 && text[i] != pattern[j]) {
            j = pi[j - 1];
        }
        if (text[i] == pattern[j]) ++j;
        if (j == PATLEN) {
            ++count;
            total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD;
            j = pi[j - 1];
        }
    }
    total = (total * 31 + count) % MOD;

    std::cout << count << '\n' << total << '\n';
}
