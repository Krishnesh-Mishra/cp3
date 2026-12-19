#include <cstdint>
#include <iostream>

struct Cell { std::int64_t value; };
std::int64_t read(const Cell& c) { return c.value; }
std::int64_t middle(const Cell& c) { return read(c); }
std::int64_t outer(const Cell& c) { return middle(c); }

int main() {
    std::int64_t total = 0;
    for (std::int64_t i = 0; i < 5000000; ++i) {
        const Cell cell{i};
        total += outer(cell);
    }
    std::cout << total << '\n';
}
