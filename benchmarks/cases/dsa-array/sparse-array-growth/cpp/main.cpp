#include <cstdint>
#include <iostream>
#include <numeric>
#include <vector>

int main() {
    constexpr std::int64_t limit = 4'000'000;
    constexpr std::int64_t period = 257;
    std::vector<std::int64_t> values;
    values.reserve((limit + period - 1) / period);
    for (std::int64_t i = 0; i < limit; ++i) {
        if (i % period == 0) values.push_back(i);
    }
    const auto checksum = std::accumulate(values.begin(), values.end(), std::int64_t{0});
    std::cout << values.size() << '\n' << checksum << '\n';
}
