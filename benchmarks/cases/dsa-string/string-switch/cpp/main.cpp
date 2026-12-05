#include <array>
#include <cstdint>
#include <iostream>
#include <string_view>

static std::int64_t classify(std::string_view key) {
    switch (key.size()) {
        case 1: return key == "a" ? 1 : 17;
        case 2: return key == "aa" ? 2 : 17;
        case 3: return key == "aaa" ? 3 : 17;
        case 4: return key == "aaaa" ? 4 : 17;
        case 5: return key == "aaaaa" ? 5 : 17;
        case 6: return key == "aaaaaa" ? 6 : 17;
        case 7: return key == "aaaaaaa" ? 7 : 17;
        case 8: return key == "aaaaaaaa" ? 8 : 17;
        case 9: return key == "aaaaaaaaa" ? 9 : 17;
        case 10: return key == "aaaaaaaaaa" ? 10 : 17;
        case 11: return key == "aaaaaaaaaaa" ? 11 : 17;
        case 12: return key == "aaaaaaaaaaaa" ? 12 : 17;
        case 13: return key == "aaaaaaaaaaaaa" ? 13 : 17;
        case 14: return key == "aaaaaaaaaaaaaa" ? 14 : 17;
        case 15: return key == "aaaaaaaaaaaaaaa" ? 15 : 17;
        case 16: return key == "aaaaaaaaaaaaaaaa" ? 16 : 17;
        default: return 17;
    }
}

int main() {
    constexpr std::array<std::string_view, 17> keys = {"a", "aa", "aaa", "aaaa", "aaaaa", "aaaaaa", "aaaaaaa", "aaaaaaaa", "aaaaaaaaa", "aaaaaaaaaa", "aaaaaaaaaaa", "aaaaaaaaaaaa", "aaaaaaaaaaaaa", "aaaaaaaaaaaaaa", "aaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaa", "miss"};
    std::int64_t checksum = 0;
    for (std::size_t i = 0; i < 2'000'000; ++i) {
        checksum += classify(keys[i % keys.size()]);
    }
    std::cout << checksum << '\n';
}
