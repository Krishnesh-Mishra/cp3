// ast-interp (cpp entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Children are constructor-injected; eval normalizes every result with
// foldEval so the values stay in i64 (see README).
//
// Expected output: 742 then 35079.

#include <cstdint>
#include <iostream>

static const std::int64_t DEPTH = 10;
static const std::int64_t REPEATS = 2000;
static const std::int64_t MOD = 65521;
static const std::uint64_t SEED = 99991;

static std::uint64_t rngState = SEED;
static std::int64_t createdNodes = 0;

struct Node {
    std::int64_t kind;
    std::int64_t value;
    Node* left;
    Node* right;

    Node(std::int64_t k, std::int64_t v, Node* l, Node* r)
        : kind(k), value(v), left(l), right(r) {}
};

static std::int64_t foldEval(std::int64_t v) {
    return ((v % MOD) + MOD) % MOD;
}

static std::uint64_t xsNext(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

static Node* build(std::int64_t depth) {
    rngState = xsNext(rngState);
    const std::uint64_t r = rngState;
    createdNodes += 1;
    if (depth == 0) {
        const std::int64_t value = static_cast<std::int64_t>(r % 100) - 50;
        return new Node(0, value, nullptr, nullptr);
    }
    const std::int64_t kind = static_cast<std::int64_t>(r % 4) + 1;
    if (kind == 1) {
        Node* left = build(depth - 1);
        return new Node(kind, 0, left, nullptr);
    }
    Node* left = build(depth - 1);
    Node* right = build(depth - 1);
    return new Node(kind, 0, left, right);
}

static std::int64_t countNodes(Node* node) {
    if (node == nullptr) return 0;
    return 1 + countNodes(node->left) + countNodes(node->right);
}

static std::int64_t evalNode(Node* node) {
    if (node == nullptr) return 0;
    if (node->kind == 0) return foldEval(node->value);
    if (node->kind == 1) return foldEval(-evalNode(node->left));
    if (node->kind == 2) return foldEval(evalNode(node->left) + evalNode(node->right));
    if (node->kind == 3) return foldEval(evalNode(node->left) * evalNode(node->right));
    return foldEval(evalNode(node->left) - evalNode(node->right));
}

int main() {
    Node* root = build(DEPTH);
    const std::int64_t nodeCount = countNodes(root);
    std::int64_t total = 0;
    for (std::int64_t pass = 0; pass < REPEATS; ++pass) {
        total = (total * 31 + foldEval(evalNode(root))) % MOD;
    }
    std::cout << nodeCount << '\n' << total << '\n';
    return 0;
}
