// iterators-generators (cpp entry) -- three hand-written iterator objects
// consumed by explicit while (hasNext()) loops: an array iterator, a
// Fibonacci generator-style iterator, and a range iterator. Same workload,
// protocol and output as every other entry (expected lines in the README).
//
// Build:  g++ -std=c++20 -O3 -o iterators-generators.exe main.cpp
// Run:    iterators-generators.exe

#include <cstdint>
#include <iostream>
#include <vector>

static const std::int64_t N = 500000;
static const std::int64_t FIB_COUNT = 100000;
static const std::int64_t RANGE_STEP = 7;
static const std::int64_t RANGE_END = 1000000;
static const std::int64_t MOD = 65521;
static const std::int64_t FIB_MOD = 1000003;

static std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

struct ArrayIter {
    const std::int64_t* arr;
    std::int64_t index;
    std::int64_t limit;

    bool hasNext() const { return index < limit; }

    std::int64_t next() {
        std::int64_t v = arr[index];
        index += 1;
        return v;
    }
};

struct FibIter {
    std::int64_t a;
    std::int64_t b;
    std::int64_t left;

    bool hasNext() const { return left > 0; }

    std::int64_t next() {
        std::int64_t v = a;
        std::int64_t na = b;
        std::int64_t nb = (a + b) % FIB_MOD;
        a = na;
        b = nb;
        left -= 1;
        return v;
    }
};

struct RangeIter {
    std::int64_t cur;
    std::int64_t step;
    std::int64_t end;

    bool hasNext() const { return cur < end; }

    std::int64_t next() {
        std::int64_t v = cur;
        cur += step;
        return v;
    }
};

int main() {
    std::uint64_t r = 12345;
    std::vector<std::int64_t> arr;
    arr.reserve((size_t)N);
    for (std::int64_t i = 0; i < N; ++i) {
        r = xs_next(r);
        arr.push_back((std::int64_t)(r % 100000));
    }

    std::int64_t consumed = 0;
    std::int64_t total = 0;

    ArrayIter arrayIter{arr.data(), 0, N};
    while (arrayIter.hasNext()) {
        std::int64_t v = arrayIter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    FibIter fibIter{0, 1, FIB_COUNT};
    while (fibIter.hasNext()) {
        std::int64_t v = fibIter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    RangeIter rangeIter{0, RANGE_STEP, RANGE_END};
    while (rangeIter.hasNext()) {
        std::int64_t v = rangeIter.next();
        consumed += 1;
        total = (total * 31 + (v % MOD)) % MOD;
    }

    std::cout << consumed << '\n' << total << '\n';
}
