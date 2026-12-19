#include <cstdint>
#include <iostream>
#include <unordered_map>

int main() {
    constexpr std::int64_t count = 160000;
    std::int64_t total = 0;
    for (std::int64_t i = 0; i < count; ++i) {
        std::unordered_map<std::int64_t, std::int64_t> map;
        for (std::int64_t key = 0; key < i % 5; ++key) {
            map.emplace(key, i * 17 + key);
        }
        const auto size = static_cast<std::int64_t>(map.size());
        const auto found = map.find(size - 1);
        total += size + (found == map.end() ? 0 : found->second);
    }
    std::cout << total << '\n';
}
