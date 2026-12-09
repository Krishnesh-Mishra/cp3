#include <cstdint>
#include <iostream>
#include <vector>

const int N = 200000;
const int MOD = 65521;

std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

std::vector<std::int32_t> generate() {
    std::vector<std::int32_t> arr(N);
    std::uint64_t r = 12345;
    for (int i = 0; i < N; ++i) {
        r = xs_next(r);
        arr[i] = static_cast<std::int32_t>(r % 1000000);
    }
    return arr;
}

template <typename Cmp>
void sortRange(std::vector<std::int32_t>& arr, std::vector<std::int32_t>& tmp,
               int lo, int hi, Cmp cmp) {
    if (hi - lo <= 1) return;
    int mid = (lo + hi) / 2;
    sortRange(arr, tmp, lo, mid, cmp);
    sortRange(arr, tmp, mid, hi, cmp);
    int i = lo;
    int j = mid;
    int k = lo;
    while (i < mid && j < hi) {
        if (cmp(arr[i], arr[j])) {
            tmp[k] = arr[i];
            ++i;
        } else {
            tmp[k] = arr[j];
            ++j;
        }
        ++k;
    }
    while (i < mid) {
        tmp[k] = arr[i];
        ++i;
        ++k;
    }
    while (j < hi) {
        tmp[k] = arr[j];
        ++j;
        ++k;
    }
    int p = lo;
    while (p < hi) {
        arr[p] = tmp[p];
        ++p;
    }
}

template <typename Cmp>
void sortWithComparator(std::vector<std::int32_t>& arr, Cmp cmp) {
    std::vector<std::int32_t> tmp(N);
    sortRange(arr, tmp, 0, N, cmp);
}

std::int32_t fold(const std::vector<std::int32_t>& arr, std::int32_t total) {
    for (int i = 0; i < N; ++i) {
        total = (total * 31 + arr[i]) % MOD;
    }
    return total;
}

int main() {
    std::int32_t total = 0;
    std::vector<std::int32_t> arr = generate();
    sortWithComparator(arr, [](std::int32_t a, std::int32_t b) { return a < b; });
    total = fold(arr, total);
    arr = generate();
    sortWithComparator(arr, [](std::int32_t a, std::int32_t b) { return a > b; });
    total = fold(arr, total);
    std::cout << N << '\n' << total << '\n';
}
