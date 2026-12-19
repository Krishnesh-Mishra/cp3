#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

const int INT_N = 1000000;
const int STRING_N = 100000;
const int OBJECT_N = 200000;
const int STRING_LEN = 8;
const int MOD = 65521;

struct Item {
    std::int64_t key;
    std::int64_t tag;
};

std::uint64_t xsNext(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

int compareStr(const std::string& a, const std::string& b) {
    std::size_t n = a.size();
    if (b.size() < n) n = b.size();
    for (std::size_t i = 0; i < n; ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    if (a.size() < b.size()) return -1;
    if (a.size() > b.size()) return 1;
    return 0;
}

void sortInts(std::vector<std::int32_t>& a, std::vector<std::int32_t>& aux) {
    const int n = static_cast<int>(a.size());
    int width = 1;
    while (width < n) {
        for (int lo = 0; lo < n; lo += 2 * width) {
            int mid = lo + width;
            if (mid > n) mid = n;
            int hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                int i = lo;
                int j = mid;
                int k = lo;
                while (i < mid && j < hi) {
                    if (a[i] <= a[j]) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (int p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

void sortStrings(std::vector<std::string>& a, std::vector<std::string>& aux) {
    const int n = static_cast<int>(a.size());
    int width = 1;
    while (width < n) {
        for (int lo = 0; lo < n; lo += 2 * width) {
            int mid = lo + width;
            if (mid > n) mid = n;
            int hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                int i = lo;
                int j = mid;
                int k = lo;
                while (i < mid && j < hi) {
                    if (compareStr(a[i], a[j]) <= 0) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (int p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

void sortItems(std::vector<Item>& a, std::vector<Item>& aux) {
    const int n = static_cast<int>(a.size());
    int width = 1;
    while (width < n) {
        for (int lo = 0; lo < n; lo += 2 * width) {
            int mid = lo + width;
            if (mid > n) mid = n;
            int hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                int i = lo;
                int j = mid;
                int k = lo;
                while (i < mid && j < hi) {
                    if (a[i].key <= a[j].key) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (int p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

int main() {
    std::uint64_t r = 12345;
    std::int64_t total = 0;

    std::vector<std::int32_t> ints(INT_N);
    for (int i = 0; i < INT_N; ++i) {
        r = xsNext(r);
        ints[i] = static_cast<std::int32_t>(r % 1000000);
    }
    std::vector<std::int32_t> auxInts(INT_N);
    sortInts(ints, auxInts);
    for (const auto v : ints) total = (total * 31 + (v % MOD)) % MOD;

    std::vector<std::string> strings(STRING_N);
    for (int i = 0; i < STRING_N; ++i) {
        std::string s;
        s.reserve(STRING_LEN);
        for (int j = 0; j < STRING_LEN; ++j) {
            r = xsNext(r);
            s.push_back(static_cast<char>(97 + static_cast<int>(r % 26)));
        }
        strings[i] = s;
    }
    std::vector<std::string> auxStrings(STRING_N);
    sortStrings(strings, auxStrings);
    for (const auto& s : strings) {
        for (std::size_t j = 0; j < s.size(); ++j) {
            total = (total * 31 + static_cast<unsigned char>(s[j])) % MOD;
        }
    }

    std::vector<Item> items(OBJECT_N);
    for (int i = 0; i < OBJECT_N; ++i) {
        r = xsNext(r);
        items[i] = Item{static_cast<std::int64_t>(r % 100000), i};
    }
    std::vector<Item> auxItems(OBJECT_N);
    sortItems(items, auxItems);
    for (const auto& item : items) total = (total * 31 + (item.tag % MOD)) % MOD;

    std::cout << INT_N << '\n' << total << '\n';
}
