#include <cstdint>
#include <iostream>
#include <vector>

const std::int64_t LEN = 1000000;
const std::int64_t MOD = 65521;

static std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

struct CharIter {
    const std::vector<std::int64_t>* arr;
    std::int64_t index;

    bool hasNext() const { return index < static_cast<std::int64_t>(arr->size()); }

    std::int64_t next() {
        std::int64_t v = (*arr)[index];
        index += 1;
        return v;
    }
};

int main() {
    std::uint64_t r = 97531;
    std::vector<std::int64_t> codes;
    codes.reserve((size_t)LEN);
    for (std::int64_t i = 0; i < LEN; ++i) {
        r = xs_next(r);
        codes.push_back(97 + static_cast<std::int64_t>(r % 26));
    }

    std::int64_t total = 0;
    std::int64_t vowels = 0;

    // Style 1: index loop.
    for (std::int64_t i = 0; i < LEN; ++i) {
        std::int64_t code = codes[i];
        total = (total * 31 + code) % MOD;
        if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % MOD;

    // Style 2: iterator object.
    vowels = 0;
    CharIter charIter{&codes, 0};
    while (charIter.hasNext()) {
        std::int64_t code = charIter.next();
        total = (total * 31 + code) % MOD;
        if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % MOD;

    // Style 3: reverse index loop.
    vowels = 0;
    for (std::int64_t i = LEN - 1; i >= 0; --i) {
        std::int64_t code = codes[i];
        total = (total * 31 + code) % MOD;
        if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
            vowels += 1;
        }
    }
    total = (total * 31 + vowels) % MOD;

    std::cout << LEN << '\n' << total << '\n';
}
