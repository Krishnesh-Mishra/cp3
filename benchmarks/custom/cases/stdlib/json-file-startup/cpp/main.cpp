#include <glaze/json.hpp>
#include <glaze/json/generic.hpp>

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main() {
    std::ifstream file("sample.json", std::ios::binary);
    if (!file) {
        std::cerr << "Cannot read sample.json\n";
        return 1;
    }
    const std::string text{std::istreambuf_iterator<char>(file), {}};

    glz::generic_sorted_i64 value;
    if (auto error = glz::read_json(value, text)) {
        std::cerr << glz::format_error(error, text) << '\n';
        return 1;
    }
    auto output = glz::write_json(value);
    if (!output) {
        std::cerr << glz::format_error(output.error()) << '\n';
        return 1;
    }
    std::cout << *output << '\n';
}
