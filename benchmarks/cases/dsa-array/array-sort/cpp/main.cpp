#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <future>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

std::vector<std::int32_t> makeValues() {
    std::array<std::string_view, 5> words{"India", "is", "a", "Great", "Country"};
    std::size_t a = 0;
    std::size_t b = 1;
    std::string text;
    for (int i = 0; i < 12000; ++i) {
        for (std::size_t j = words.size() - 1; j > 0; --j) {
            const auto next = (a + b) % 60;
            a = b;
            b = next;
            std::swap(words[j], words[a % (j + 1)]);
        }
        for (const auto word : words) {
            if (!text.empty()) text.push_back(' ');
            text.append(word);
        }
    }
    std::vector<std::int32_t> values;
    values.reserve(240000);
    for (unsigned char character : text) {
        if (character != ' ') values.push_back(std::tolower(character) - 'a' + 1);
    }
    return values;
}

int main(int argc, char** argv) {
    auto values = makeValues();
    if (argc > 1 && std::string_view(argv[1]) == "parallel") {
        const auto middle = values.begin() + values.size() / 2;
        auto left = std::async(std::launch::async, [&] {
            std::stable_sort(values.begin(), middle);
        });
        std::stable_sort(middle, values.end());
        left.get();
        std::inplace_merge(values.begin(), middle, values.end());
    } else {
        std::stable_sort(values.begin(), values.end());
    }
    std::int32_t checksum = 0;
    for (const auto value : values) checksum = (checksum * 31 + value) % 65521;
    std::cout << values.size() << '\n' << checksum << '\n';
}
