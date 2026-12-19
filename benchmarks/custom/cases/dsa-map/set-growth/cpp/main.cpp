#include <cstdint>
#include <iostream>
#include <unordered_set>

int main() {
    constexpr std::int64_t limit = 200'000;
    std::unordered_set<std::int64_t> items;
    items.reserve(limit);
    for (std::int64_t key = 0; key < limit; ++key) items.insert(key);
    std::int64_t checksum = 0;
    for (std::int64_t key = 0; key < limit; ++key) {
        if (items.contains(key)) checksum += key;
    }
    std::cout << items.size() << '\n' << checksum << '\n';
}
