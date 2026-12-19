#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>

struct Node {
    std::unique_ptr<Node> left, right;
};
std::unique_ptr<Node> build(int depth) {
    if (depth == 0) return std::make_unique<Node>();
    return std::make_unique<Node>(Node{build(depth - 1), build(depth - 1)});
}
std::int64_t count(const Node& tree) {
    return tree.left ? 1 + count(*tree.left) + count(*tree.right) : 1;
}
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    int maximum = std::max(6, std::stoi(argv[1]));
    int stretch = maximum + 1;
    std::cout << "stretch tree of depth " << stretch << "\t check: " << count(*build(stretch)) << '\n';
    auto long_lived = build(maximum);
    for (int depth = 4; depth <= maximum; depth += 2) {
        std::int64_t iterations = 1LL << (maximum - depth + 4), sum = 0;
        for (std::int64_t i = 0; i < iterations; ++i) sum += count(*build(depth));
        std::cout << iterations << "\t trees of depth " << depth << "\t check: " << sum << '\n';
    }
    std::cout << "long lived tree of depth " << maximum << "\t check: " << count(*long_lived) << '\n';
}
