#include <cstdint>
#include <iostream>
#include <vector>

const std::int64_t WORDS = 20000;
const std::int64_t MOD = 65521;

std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

// Uniform representation: the text is an i64 code array (one code per
// character), built word by word with a single space code 32 between
// words. No string is ever materialised; split/join/replace/indexOf
// below are hand-written loops over these code arrays.
std::vector<std::int64_t> build() {
    std::uint64_t r = 12345;
    std::vector<std::int64_t> text;
    for (std::int64_t w = 0; w < WORDS; ++w) {
        if (w > 0) text.push_back(32);
        r = xs_next(r);
        std::int64_t len = 3 + static_cast<std::int64_t>(r % 8);
        for (std::int64_t j = 0; j < len; ++j) {
            r = xs_next(r);
            text.push_back(97 + static_cast<std::int64_t>(r % 26));
        }
    }
    return text;
}

int main() {
    std::vector<std::int64_t> text = build();
    std::int64_t total = 0;

    // split: hand scan on space code 32; parts are the maximal runs
    // between spaces (single spaces, so no empty parts). Record each
    // part's start/length and fold len, first code, last code.
    std::vector<std::int64_t> starts;
    std::vector<std::int64_t> lens;
    std::int64_t n = static_cast<std::int64_t>(text.size());
    std::int64_t i = 0;
    while (i < n) {
        if (text[i] == 32) {
            ++i;
            continue;
        }
        std::int64_t start = i;
        while (i < n && text[i] != 32) ++i;
        std::int64_t len = i - start;
        starts.push_back(start);
        lens.push_back(len);
        total = (total * 31 + len) % MOD;
        total = (total * 31 + text[start]) % MOD;
        total = (total * 31 + text[start + len - 1]) % MOD;
    }
    std::int64_t parts = static_cast<std::int64_t>(starts.size());

    // join: hand copy of the parts into a new code array with '-'
    // code 45 between parts; fold the joined length, then every code.
    std::vector<std::int64_t> joined;
    for (std::int64_t p = 0; p < parts; ++p) {
        if (p > 0) joined.push_back(45);
        for (std::int64_t k = 0; k < lens[p]; ++k) {
            joined.push_back(text[starts[p] + k]);
        }
    }
    total = (total * 31 + static_cast<std::int64_t>(joined.size())) % MOD;
    for (std::int64_t c : joined) {
        total = (total * 31 + c) % MOD;
    }

    // indexOf on the ORIGINAL text array: hand search for the pattern
    // codes [116, 104, 101] ("the"), counting overlapping occurrences.
    // Fold the first index (-1 folds as 0), then the count.
    std::int64_t first = -1;
    std::int64_t count = 0;
    i = 0;
    while (i + 3 <= n) {
        if (text[i] == 116 && text[i + 1] == 104 && text[i + 2] == 101) {
            if (first == -1) first = i;
            ++count;
        }
        ++i;
    }
    total = (total * 31 + (first >= 0 ? first : 0)) % MOD;
    total = (total * 31 + count) % MOD;

    // replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
    // array in place, counting replacements; fold the count, then roll
    // every code of the replaced array into the total.
    std::int64_t repl = 0;
    for (std::int64_t j = 0; j < static_cast<std::int64_t>(joined.size()); ++j) {
        if (joined[j] == 101) {
            joined[j] = 69;
            ++repl;
        }
    }
    total = (total * 31 + repl) % MOD;
    for (std::int64_t c : joined) {
        total = (total * 31 + c) % MOD;
    }

    std::cout << parts << '\n' << total << '\n';
}
