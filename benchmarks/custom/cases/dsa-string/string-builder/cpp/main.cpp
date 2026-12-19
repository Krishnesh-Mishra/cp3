#include <cstdint>
#include <iostream>
#include <vector>

// string-builder -- hand-written Builder over a growable code array:
// appends 100000 pieces of 6 codes each (a letter code and five digit
// codes from an xorshift64 stream seeded with 2468), folding a
// snapshot every 10000 pieces and the full buffer at the end, then
// rebuilds the first 1000 pieces by hand copying into a fresh array
// each step (quadratic concat) and folds that too. Codes are stored
// as ints; no string type is involved.

const std::int64_t SEED = 2468;
const std::int64_t PIECES = 100000;
const std::int64_t SNAP_EVERY = 10000;
const std::int64_t CONCAT_PIECES = 1000;
const std::int64_t MOD = 65521;

struct Builder {
    std::vector<std::int64_t> buf;

    void appendCode(std::int64_t code) {
        buf.push_back(code);
    }

    void appendPiece(const std::vector<std::int64_t>& piece) {
        for (std::int64_t code : piece) {
            appendCode(code);
        }
    }

    const std::vector<std::int64_t>& toCodes() const {
        return buf;
    }
};

std::uint64_t xsNext(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

// Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
std::int64_t foldRange(const std::vector<std::int64_t>& codes, std::int64_t lo, std::int64_t hi) {
    std::int64_t hash = 0;
    for (std::int64_t i = lo; i < hi; ++i) {
        hash = (hash * 31 + codes[static_cast<std::size_t>(i)]) % MOD;
    }
    return hash;
}

int main() {
    std::int64_t total = 0;
    std::uint64_t state = static_cast<std::uint64_t>(SEED);
    Builder b;
    for (std::int64_t p = 0; p < PIECES; ++p) {
        std::vector<std::int64_t> piece;
        state = xsNext(state);
        piece.push_back(97 + static_cast<std::int64_t>(state % 26));
        for (int k = 0; k < 5; ++k) {
            state = xsNext(state);
            piece.push_back(48 + static_cast<std::int64_t>(state % 10));
        }
        b.appendPiece(piece);
        if ((p + 1) % SNAP_EVERY == 0) {
            const std::vector<std::int64_t>& snapshot = b.toCodes();
            std::int64_t snapLen = static_cast<std::int64_t>(snapshot.size());
            total = (total * 31 + (snapLen % MOD)) % MOD;
            total = (total * 31 + foldRange(snapshot, snapLen - 16, snapLen)) % MOD;
        }
    }

    std::int64_t finalLen = static_cast<std::int64_t>(b.toCodes().size());
    total = (total * 31 + (finalLen % MOD)) % MOD;
    total = (total * 31 + foldRange(b.toCodes(), 0, finalLen)) % MOD;

    // Concat phase: regenerate the same stream from the seed and
    // rebuild its first CONCAT_PIECES pieces by hand-copying into a
    // fresh array each step.
    state = static_cast<std::uint64_t>(SEED);
    std::vector<std::int64_t> s;
    for (std::int64_t q = 0; q < CONCAT_PIECES; ++q) {
        std::vector<std::int64_t> piece;
        state = xsNext(state);
        piece.push_back(97 + static_cast<std::int64_t>(state % 26));
        for (int k = 0; k < 5; ++k) {
            state = xsNext(state);
            piece.push_back(48 + static_cast<std::int64_t>(state % 10));
        }
        std::vector<std::int64_t> t;
        for (std::int64_t code : s) {
            t.push_back(code);
        }
        for (std::int64_t code : piece) {
            t.push_back(code);
        }
        s = t;
    }

    std::int64_t concatLen = static_cast<std::int64_t>(s.size());
    total = (total * 31 + (concatLen % MOD)) % MOD;
    total = (total * 31 + foldRange(s, 0, concatLen)) % MOD;

    std::cout << finalLen << '\n' << total << '\n';
}
