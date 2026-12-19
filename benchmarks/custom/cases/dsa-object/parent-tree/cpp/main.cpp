#include <cstdint>
#include <iostream>
#include <memory>

const int DEPTH = 14;
const int PASSES = 4;
const int MOD = 65521;

struct Node {
    std::int64_t value;
    std::weak_ptr<Node> parent;
    std::shared_ptr<Node> left;
    std::shared_ptr<Node> right;

    Node(std::int64_t v, std::weak_ptr<Node> p)
        : value(v), parent(p), left(nullptr), right(nullptr) {}
};

std::shared_ptr<Node> build(int depth, std::weak_ptr<Node> parent, std::int64_t idx) {
    auto node = std::make_shared<Node>(((idx * 31 + 7) % 10007) + 1, parent);
    if (depth > 0) {
        node->left = build(depth - 1, std::weak_ptr<Node>(node), idx * 2);
        node->right = build(depth - 1, std::weak_ptr<Node>(node), idx * 2 + 1);
    }
    return node;
}

std::int64_t visit(const std::shared_ptr<Node>& node, std::int64_t total) {
    total = (total * 31 + node->value) % MOD;
    std::weak_ptr<Node> weak = node->parent;
    while (true) {
        auto p = weak.lock();
        if (!p) break;
        total = (total * 31 + p->value) % MOD;
        weak = p->parent;
    }
    if (node->left) total = visit(node->left, total);
    if (node->right) total = visit(node->right, total);
    return total;
}

int main() {
    auto root = build(DEPTH, std::weak_ptr<Node>{}, 1);
    std::int64_t total = 0;
    for (int pass = 0; pass < PASSES; ++pass) {
        total = visit(root, total);
    }
    std::cout << 32767 << '\n' << total << '\n';
}
