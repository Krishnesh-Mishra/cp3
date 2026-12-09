#include <cstdint>
#include <iostream>

const long long ITERATIONS = 100000;
const long long KEY_MOD = 1000000;
const long long MOD = 65521;

long long size = 0;

struct Node {
    long long key;
    Node* left;
    Node* right;

    Node(long long k, Node* l, Node* r) : key(k), left(l), right(r) {}
};

static std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

Node* insert(Node* root, long long key) {
    if (root == nullptr) {
        size += 1;
        return new Node(key, nullptr, nullptr);
    }
    if (key < root->key) {
        root->left = insert(root->left, key);
    } else if (key > root->key) {
        root->right = insert(root->right, key);
    }
    return root;
}

// Search returns steps when found and -steps when not found (0 for an
// empty tree); steps counts the nodes visited.
long long search(Node* root, long long key) {
    if (root == nullptr) return 0;
    if (key == root->key) return 1;
    long long rest = 0;
    if (key < root->key) {
        rest = search(root->left, key);
    } else {
        rest = search(root->right, key);
    }
    if (rest > 0) return rest + 1;
    if (rest < 0) return rest - 1;
    return -1;
}

long long minKey(Node* root) {
    if (root->left == nullptr) return root->key;
    return minKey(root->left);
}

Node* deleteNode(Node* root, long long key) {
    if (root == nullptr) return nullptr;
    if (key < root->key) {
        root->left = deleteNode(root->left, key);
        return root;
    }
    if (key > root->key) {
        root->right = deleteNode(root->right, key);
        return root;
    }
    if (root->left == nullptr) {
        size -= 1;
        return root->right;
    }
    if (root->right == nullptr) {
        size -= 1;
        return root->left;
    }
    long long succ = minKey(root->right);
    root->key = succ;
    root->right = deleteNode(root->right, succ);
    return root;
}

int main() {
    Node* root = nullptr;
    std::uint64_t r = 12345;
    for (long long i = 0; i < ITERATIONS; ++i) {
        r = xs_next(r);
        long long key = (long long)(r % (std::uint64_t)KEY_MOD);
        root = insert(root, key);
    }

    long long total = 0;
    long long foundCount2 = 0;
    r = 12345;
    for (long long i = 0; i < ITERATIONS; ++i) {
        r = xs_next(r);
        long long key = (long long)(r % (std::uint64_t)KEY_MOD);
        long long result = search(root, key);
        long long steps = result >= 0 ? result : -result;
        total = (total * 31 + steps) % MOD;
        if (result > 0) {
            total = (total * 31 + key) % MOD;
            foundCount2 += 1;
        }
    }

    r = 12345;
    for (long long i = 0; i < ITERATIONS; ++i) {
        r = xs_next(r);
        long long key = (long long)(r % (std::uint64_t)KEY_MOD);
        if (i % 2 == 0) {
            root = deleteNode(root, key);
        }
    }

    r = 12345;
    for (long long i = 0; i < ITERATIONS; ++i) {
        r = xs_next(r);
        long long key = (long long)(r % (std::uint64_t)KEY_MOD);
        long long result = search(root, key);
        long long steps = result >= 0 ? result : -result;
        total = (total * 31 + steps) % MOD;
        if (result > 0) {
            total = (total * 31 + key) % MOD;
        }
    }

    std::cout << size << '\n' << total << '\n';
    return 0;
}
