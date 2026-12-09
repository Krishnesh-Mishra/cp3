#include <cstdint>
#include <iostream>
#include <vector>

const int LEN = 200000;
const int PASSES = 4;
const int MOD = 65521;

static inline uint64_t xs_next(uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

std::vector<std::int64_t> generate() {
    std::vector<std::int64_t> codes;
    codes.reserve(LEN);
    uint64_t r = 777777;
    for (int i = 0; i < LEN; ++i) {
        r = xs_next(r);
        codes.push_back(static_cast<std::int64_t>(r % 256));
    }
    return codes;
}

std::int64_t upper(std::int64_t c) {
    if (c >= 97 && c <= 122) {
        return c - 32;
    } else if (c >= 224 && c <= 254 && c != 247) {
        return c - 32;
    } else if (c == 255) {
        return 255;
    } else {
        return c;
    }
}

std::int64_t fold_pass(const std::vector<std::int64_t>& codes, std::int64_t total0) {
    std::int64_t total = total0;
    std::int64_t changed = 0;
    for (int i = 0; i < LEN; ++i) {
        std::int64_t c = codes[i];
        std::int64_t up = upper(c);
        if (up != c) {
            changed += 1;
        }
        total = (total * 31 + up) % MOD;
    }
    total = (total * 31 + changed) % MOD;
    return total;
}

int main() {
    std::vector<std::int64_t> codes = generate();
    std::int64_t total = 0;
    for (int pass = 0; pass < PASSES; ++pass) {
        total = fold_pass(codes, total);
    }
    std::cout << LEN << '\n' << total << '\n';
}
