// hash-string-int (cpp entry) -- one hand-written open-addressing table
// (parallel arrays, linear probing) exercised with integer keys, then reset
// and exercised with string keys. No std hash container is used.
//
// Build:  g++ -std=c++20 -O3 -o hash-string-int.exe main.cpp
// Run:    hash-string-int.exe
//
// Expected output: 181169 then 34992.

#include <cstdint>
#include <iostream>
#include <string>

static const int CAP = 524288;
static const std::uint64_t CAPMASK = 524287ULL;
static const std::int64_t INT_OPS = 200000;
static const std::int64_t STR_OPS = 100000;
static const std::int64_t MOD = 65521;

static std::uint8_t usedArr[CAP];
static std::int64_t keyIntArr[CAP];
static std::uint64_t keyHashArr[CAP];
static std::int64_t valArr[CAP];
static std::string strArr[CAP];

static std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

static std::uint64_t hash_int(std::uint64_t key) {
    std::uint64_t z = key + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static std::uint64_t hash_string(const std::string& s) {
    std::uint64_t h = 14695981039346656037ULL;
    for (char ch : s) {
        std::uint64_t c = static_cast<std::uint64_t>(static_cast<unsigned char>(ch) - 'a');
        h = (h ^ c) * 1099511628211ULL;
    }
    return h;
}

static std::int64_t put_int(std::int64_t key, std::int64_t value) {
    std::uint64_t h = hash_int(static_cast<std::uint64_t>(key));
    std::size_t idx = static_cast<std::size_t>(h & CAPMASK);
    while (usedArr[idx] != 0) {
        if (keyHashArr[idx] == h && keyIntArr[idx] == key) {
            valArr[idx] = value;
            return 0;
        }
        idx = (idx + 1) & static_cast<std::size_t>(CAPMASK);
    }
    usedArr[idx] = 1;
    keyIntArr[idx] = key;
    keyHashArr[idx] = h;
    valArr[idx] = value;
    return 1;
}

static std::int64_t get_int(std::int64_t key) {
    std::uint64_t h = hash_int(static_cast<std::uint64_t>(key));
    std::size_t idx = static_cast<std::size_t>(h & CAPMASK);
    while (usedArr[idx] != 0) {
        if (keyHashArr[idx] == h && keyIntArr[idx] == key) {
            return valArr[idx];
        }
        idx = (idx + 1) & static_cast<std::size_t>(CAPMASK);
    }
    return -1;
}

static std::int64_t put_string(const std::string& s, std::int64_t value) {
    std::uint64_t h = hash_string(s);
    std::size_t idx = static_cast<std::size_t>(h & CAPMASK);
    while (usedArr[idx] != 0) {
        if (keyHashArr[idx] == h && strArr[idx] == s) {
            valArr[idx] = value;
            return 0;
        }
        idx = (idx + 1) & static_cast<std::size_t>(CAPMASK);
    }
    usedArr[idx] = 1;
    keyHashArr[idx] = h;
    strArr[idx] = s;
    valArr[idx] = value;
    return 1;
}

static std::int64_t get_string(const std::string& s) {
    std::uint64_t h = hash_string(s);
    std::size_t idx = static_cast<std::size_t>(h & CAPMASK);
    while (usedArr[idx] != 0) {
        if (keyHashArr[idx] == h && strArr[idx] == s) {
            return valArr[idx];
        }
        idx = (idx + 1) & static_cast<std::size_t>(CAPMASK);
    }
    return -1;
}

int main() {
    std::uint64_t r = 12345;
    std::int64_t distinctInt = 0;
    std::int64_t total = 0;
    for (std::int64_t i = 0; i < INT_OPS; ++i) {
        r = xs_next(r);
        std::int64_t key = static_cast<std::int64_t>(r % 1000000ULL);
        distinctInt += put_int(key, key * 3 + 1);
    }
    r = 12345;
    for (std::int64_t i = 0; i < INT_OPS; ++i) {
        r = xs_next(r);
        std::int64_t key = static_cast<std::int64_t>(r % 1000000ULL);
        std::int64_t found = get_int(key);
        std::int64_t fv = found < 0 ? 0 : found;
        total = (total * 31 + (fv % MOD)) % MOD;
    }
    total = (total * 31 + distinctInt) % MOD;

    for (int i = 0; i < CAP; ++i) {
        usedArr[i] = 0;
    }
    std::int64_t distinctString = 0;
    r = 12345;
    for (std::int64_t i = 0; i < STR_OPS; ++i) {
        std::string s;
        s.reserve(8);
        std::int64_t first = 0;
        std::int64_t last = 0;
        for (std::int64_t j = 0; j < 8; ++j) {
            r = xs_next(r);
            std::int64_t c = static_cast<std::int64_t>(r % 26ULL);
            if (j == 0) first = c;
            if (j == 7) last = c;
            s.push_back(static_cast<char>('a' + c));
        }
        distinctString += put_string(s, first * 100 + last);
    }
    r = 12345;
    for (std::int64_t i = 0; i < STR_OPS; ++i) {
        std::string s;
        s.reserve(8);
        for (std::int64_t j = 0; j < 8; ++j) {
            r = xs_next(r);
            std::int64_t c = static_cast<std::int64_t>(r % 26ULL);
            s.push_back(static_cast<char>('a' + c));
        }
        std::int64_t found = get_string(s);
        std::int64_t fv = found < 0 ? 0 : found;
        total = (total * 31 + (fv % MOD)) % MOD;
    }
    total = (total * 31 + distinctString) % MOD;

    std::cout << distinctInt << '\n' << total << '\n';
    return 0;
}
