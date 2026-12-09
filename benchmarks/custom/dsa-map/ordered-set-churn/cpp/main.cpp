#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

static std::string keyFor(const std::string& prefix, int index) {
    const auto digits = std::to_string(index);
    return prefix + std::string(6 - digits.size(), '0') + digits;
}

int main() {
    constexpr int limit = 10'000, removed = 6'000;
    std::string prefix;
    for (int i = 0; i < 10; ++i) prefix += "set-key-";
    std::unordered_set<std::string> items;
    std::vector<const std::string*> order;
    for (int i = 0; i < limit; ++i) {
        order.push_back(&*items.emplace(keyFor(prefix, i)).first);
    }
    for (int i = 0; i < removed; ++i) {
        order[i] = nullptr;
        items.erase(keyFor(prefix, i));
    }
    for (int i = 0; i < removed; ++i) {
        order.push_back(&*items.emplace(keyFor(prefix, i)).first);
    }
    std::vector<std::string> values;
    values.reserve(items.size());
    for (const auto* value : order) {
        if (value) values.push_back(*value);
    }
    std::int64_t checksum = 0;
    for (const auto& value : values) {
        checksum = (checksum * 31 + std::stoll(value.substr(80))) % 1'000'000'007;
    }
    std::cout << values.size() << '\n' << checksum << '\n';
}
