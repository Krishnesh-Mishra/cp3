#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

static std::string keyFor(const std::string& prefix, int index) {
    const auto digits = std::to_string(index);
    return prefix + std::string(6 - digits.size(), '0') + digits;
}

int main() {
    constexpr int limit = 150'000, removed = 100'000;
    std::string prefix;
    for (int i = 0; i < 10; ++i) prefix += "map-key-";
    std::unordered_map<std::string, std::int64_t> map;
    std::vector<const std::int64_t*> order;
    for (int i = 0; i < limit; ++i) {
        order.push_back(&map.emplace(keyFor(prefix, i), i).first->second);
    }
    for (int i = 0; i < removed; ++i) {
        order[i] = nullptr;
        map.erase(keyFor(prefix, i));
    }
    for (int i = 0; i < removed; ++i) {
        order.push_back(&map.emplace(keyFor(prefix, i), i).first->second);
    }
    std::vector<std::int64_t> values;
    values.reserve(map.size());
    for (const auto* value : order) {
        if (value) values.push_back(*value);
    }
    std::int64_t checksum = 0;
    for (const auto value : values) checksum = (checksum * 31 + value) % 1'000'000'007;
    std::cout << values.size() << '\n' << checksum << '\n';
}
