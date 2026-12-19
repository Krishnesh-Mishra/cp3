#include <cstdint>
#include <iostream>
#include <vector>

std::vector<std::int64_t> make_triple(std::int64_t value) {
    return {value, value + 1, value + 2};
}

int main() {
    std::int64_t total = 0;
    for (std::int64_t i = 0; i < 3000000; ++i) {
        const auto values = make_triple(i);
        total += values[0] + values[1] + values[2];
    }
    std::cout << total << '\n';
}
