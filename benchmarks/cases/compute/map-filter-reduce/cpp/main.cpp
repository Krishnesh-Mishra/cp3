#include <cstdint>
#include <iostream>
#include <vector>

const int N = 1000000;
const int PASSES = 4;
const int MOD = 65521;

std::uint64_t xsNext(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

template <typename F>
std::vector<std::int64_t> mapArr(const std::vector<std::int64_t>& arr, F f) {
    std::vector<std::int64_t> out(arr.size());
    for (std::size_t i = 0; i < arr.size(); ++i) {
        out[i] = f(arr[i]);
    }
    return out;
}

template <typename Pred>
std::vector<std::int64_t> filterArr(const std::vector<std::int64_t>& arr, Pred pred) {
    std::vector<std::int64_t> out;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        if (pred(arr[i])) {
            out.push_back(arr[i]);
        }
    }
    return out;
}

template <typename F>
std::int64_t reduceArr(const std::vector<std::int64_t>& arr, std::int64_t init, F f) {
    std::int64_t acc = init;
    for (std::size_t i = 0; i < arr.size(); ++i) {
        acc = f(acc, arr[i]);
    }
    return acc;
}

int main() {
    std::vector<std::int64_t> base(N);
    std::uint64_t r = 12345;
    for (int i = 0; i < N; ++i) {
        r = xsNext(r);
        base[i] = static_cast<std::int64_t>(r % 1000);
    }

    std::int64_t total = 0;
    for (int pass = 0; pass < PASSES; ++pass) {
        std::vector<std::int64_t> mapped = mapArr(base, [](std::int64_t x) { return x * 3 + 1; });
        std::vector<std::int64_t> filtered =
            filterArr(mapped, [](std::int64_t x) { return (x % 7) < 3; });
        std::int64_t reduced =
            reduceArr(filtered, 0, [](std::int64_t acc, std::int64_t x) { return (acc * 31 + x) % MOD; });
        total = (total * 31 + reduced) % MOD;
    }
    std::cout << N << '\n' << total << '\n';
}
