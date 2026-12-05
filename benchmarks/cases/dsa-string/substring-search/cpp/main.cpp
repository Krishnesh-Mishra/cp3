#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

int main() {
    std::string storage;
    for (int i = 0; i < 1024; ++i) {
        storage += "abcde01234";
    }
    const std::string_view text(storage);
    std::uint64_t checksum = 0;
    for (std::size_t i = 0; i < 500'000; ++i) {
        const std::size_t start = i % 127;
        const std::size_t end = 2048 + i % 251;
        const auto range = text.substr(start, end - start);
        checksum += range.find("01234");
        checksum += range.rfind("abcde");
    }
    std::cout << checksum << '\n';
}
