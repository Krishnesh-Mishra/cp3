#include <cstdint>
#include <iostream>
#include <vector>

const int SEG_LEN = 250000;
const int MOD = 65521;

static std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

int main() {
    std::uint64_t state = 12345;
    std::int32_t total = 0;

    // Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
    std::vector<int> one;
    one.reserve(SEG_LEN);
    for (int i = 0; i < SEG_LEN; ++i) {
        state = xs_next(state);
        one.push_back(static_cast<int>(state % 26));
    }
    int countOne = 0;
    for (int i = 0; i < SEG_LEN; ++i) {
        total = (total * 31 + one[i]) % MOD;
        ++countOne;
    }

    // Segment THREE: 250000 residues repeating "acgtacgtac"
    // (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
    const int pattern[10] = {0, 2, 6, 19, 0, 2, 6, 19, 0, 2};
    std::vector<int> three;
    three.reserve(SEG_LEN);
    for (int i = 0; i < SEG_LEN; ++i) {
        three.push_back(pattern[i % 10]);
    }
    int countThree = 0;
    for (int i = 0; i < SEG_LEN; ++i) {
        total = (total * 31 + three[i]) % MOD;
        ++countThree;
    }

    // Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
    // same stream (weights a=30, c=20, g=20, t=30).
    std::vector<int> two;
    two.reserve(SEG_LEN);
    for (int i = 0; i < SEG_LEN; ++i) {
        state = xs_next(state);
        std::uint64_t draw = state % 100;
        int code = 0;
        if (draw < 30) {
            code = 0;
        } else if (draw < 50) {
            code = 2;
        } else if (draw < 70) {
            code = 6;
        } else {
            code = 19;
        }
        two.push_back(code);
    }
    int countTwo = 0;
    for (int i = 0; i < SEG_LEN; ++i) {
        total = (total * 31 + two[i]) % MOD;
        ++countTwo;
    }

    std::cout << countOne + countThree + countTwo << '\n' << total << '\n';
}
