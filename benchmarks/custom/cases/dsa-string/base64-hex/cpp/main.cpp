// base64-hex (cpp entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere.
//
// Build:  g++ -std=c++20 -O3 -o base64-hex.exe main.cpp
// Run:    base64-hex.exe

#include <cstdint>
#include <iostream>
#include <vector>

static const std::int64_t kLen = 300003;
static const std::int64_t kMod = 65521;
static const char* kAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::uint64_t xsNext(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

int main() {
    std::vector<std::int64_t> bytes;
    bytes.reserve(static_cast<std::size_t>(kLen));
    std::uint64_t state = 11223;
    for (std::int64_t i = 0; i < kLen; ++i) {
        state = xsNext(state);
        bytes.push_back(static_cast<std::int64_t>(state % 256));
    }

    std::int64_t total = 0;

    // Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
    // table[d]. Fold each digit value (hi, then lo) itself, 0..15.
    for (std::int64_t i = 0; i < kLen; ++i) {
        const std::int64_t b = bytes[static_cast<std::size_t>(i)];
        const std::int64_t hi = b / 16;
        const std::int64_t lo = b % 16;
        total = (total * 31 + hi) % kMod;
        total = (total * 31 + lo) % kMod;
    }

    // Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
    // in order; LEN is divisible by 3, so there are no '=' pads here.
    for (std::int64_t i = 0; i < kLen; i += 3) {
        const std::int64_t b0 = bytes[static_cast<std::size_t>(i)];
        const std::int64_t b1 = bytes[static_cast<std::size_t>(i + 1)];
        const std::int64_t b2 = bytes[static_cast<std::size_t>(i + 2)];
        const std::int64_t n = (b0 << 16) | (b1 << 8) | b2;
        const std::int64_t idx0 = (n >> 18) & 63;
        const std::int64_t idx1 = (n >> 12) & 63;
        const std::int64_t idx2 = (n >> 6) & 63;
        const std::int64_t idx3 = n & 63;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[idx0]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[idx1]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[idx2]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[idx3]))) % kMod;
    }

    // Phase 3: tail padding. Missing bytes are zero for the index
    // computation; pad positions fold '=' (61) instead of a code.
    {
        const std::int64_t n1 = (200 << 16);
        const std::int64_t t0 = (n1 >> 18) & 63;
        const std::int64_t t1 = (n1 >> 12) & 63;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[t0]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[t1]))) % kMod;
        total = (total * 31 + 61) % kMod;
        total = (total * 31 + 61) % kMod;
    }
    {
        const std::int64_t n2 = (200 << 16) | (201 << 8);
        const std::int64_t t0 = (n2 >> 18) & 63;
        const std::int64_t t1 = (n2 >> 12) & 63;
        const std::int64_t t2 = (n2 >> 6) & 63;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[t0]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[t1]))) % kMod;
        total = (total * 31 +
                 static_cast<std::int64_t>(
                     static_cast<unsigned char>(kAlphabet[t2]))) % kMod;
        total = (total * 31 + 61) % kMod;
    }

    // Phase 4: hand-decode. Regenerate the Phase 2 indices from the
    // bytes identically, decode each triple back to bytes, fold them.
    for (std::int64_t i = 0; i < kLen; i += 3) {
        const std::int64_t b0 = bytes[static_cast<std::size_t>(i)];
        const std::int64_t b1 = bytes[static_cast<std::size_t>(i + 1)];
        const std::int64_t b2 = bytes[static_cast<std::size_t>(i + 2)];
        const std::int64_t n = (b0 << 16) | (b1 << 8) | b2;
        const std::int64_t idx0 = (n >> 18) & 63;
        const std::int64_t idx1 = (n >> 12) & 63;
        const std::int64_t idx2 = (n >> 6) & 63;
        const std::int64_t idx3 = n & 63;
        const std::int64_t d0 = (idx0 << 2) | (idx1 >> 4);
        const std::int64_t d1 = ((idx1 & 15) << 4) | (idx2 >> 2);
        const std::int64_t d2 = ((idx2 & 3) << 6) | idx3;
        total = (total * 31 + d0) % kMod;
        total = (total * 31 + d1) % kMod;
        total = (total * 31 + d2) % kMod;
    }

    std::cout << kLen << '\n' << total << '\n';
    return 0;
}
