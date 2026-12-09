#include <cstdint>
#include <iostream>

const std::int64_t N = 100000;
const std::int64_t MOD = 65521;

std::int64_t g_size = 0;
std::int64_t g_steps = 0;

struct Node {
    std::int64_t key;
    std::int64_t height;
    Node* left;
    Node* right;

    Node(std::int64_t key_, std::int64_t height_, Node* left_, Node* right_)
        : key(key_), height(height_), left(left_), right(right_) {}
};

std::int64_t height(Node* node) {
    if (node == nullptr) return 0;
    return node->height;
}

std::int64_t balance(Node* node) {
    if (node == nullptr) return 0;
    return height(node->left) - height(node->right);
}

void updateHeight(Node* node) {
    std::int64_t lh = height(node->left);
    std::int64_t rh = height(node->right);
    node->height = 1 + (lh > rh ? lh : rh);
}

Node* rotateRight(Node* y) {
    Node* x = y->left;
    Node* t = x->right;
    x->right = y;
    y->left = t;
    updateHeight(y);
    updateHeight(x);
    return x;
}

Node* rotateLeft(Node* x) {
    Node* y = x->right;
    Node* t = y->left;
    y->left = x;
    x->right = t;
    updateHeight(x);
    updateHeight(y);
    return y;
}

Node* insertKey(Node* root, std::int64_t key) {
    if (root == nullptr) {
        g_size += 1;
        return new Node(key, 1, nullptr, nullptr);
    }
    if (key < root->key) {
        root->left = insertKey(root->left, key);
    } else if (key > root->key) {
        root->right = insertKey(root->right, key);
    } else {
        return root;
    }
    updateHeight(root);
    std::int64_t bal = balance(root);
    if (bal > 1 && root->left != nullptr) {
        if (key < root->left->key) return rotateRight(root);
        if (key > root->left->key) {
            root->left = rotateLeft(root->left);
            return rotateRight(root);
        }
    }
    if (bal < -1 && root->right != nullptr) {
        if (key > root->right->key) return rotateLeft(root);
        if (key < root->right->key) {
            root->right = rotateRight(root->right);
            return rotateLeft(root);
        }
    }
    return root;
}

std::int64_t minKey(Node* node) {
    Node* cur = node;
    while (cur->left != nullptr) {
        cur = cur->left;
    }
    return cur->key;
}

Node* deleteKey(Node* root, std::int64_t key) {
    if (root == nullptr) return nullptr;
    if (key < root->key) {
        root->left = deleteKey(root->left, key);
    } else if (key > root->key) {
        root->right = deleteKey(root->right, key);
    } else {
        if (root->left == nullptr) {
            g_size -= 1;
            return root->right;
        }
        if (root->right == nullptr) {
            g_size -= 1;
            return root->left;
        }
        root->key = minKey(root->right);
        root->right = deleteKey(root->right, root->key);
    }
    updateHeight(root);
    std::int64_t bal = balance(root);
    if (bal > 1) {
        if (balance(root->left) < 0) {
            root->left = rotateLeft(root->left);
        }
        return rotateRight(root);
    }
    if (bal < -1) {
        if (balance(root->right) > 0) {
            root->right = rotateRight(root->right);
        }
        return rotateLeft(root);
    }
    return root;
}

bool searchKey(Node* root, std::int64_t key) {
    if (root == nullptr) return false;
    g_steps += 1;
    if (key == root->key) return true;
    if (key < root->key) return searchKey(root->left, key);
    return searchKey(root->right, key);
}

int main() {
    Node* root = nullptr;
    std::int64_t total = 0;
    for (std::int64_t k = 0; k < N; ++k) {
        root = insertKey(root, k);
    }
    total = (total * 31 + height(root)) % MOD;
    for (std::int64_t k = 0; k < N; ++k) {
        g_steps = 0;
        bool found = searchKey(root, k);
        total = (total * 31 + g_steps) % MOD;
        if (found) total = (total * 31 + k) % MOD;
    }
    for (std::int64_t k = 0; k < N; k += 2) {
        root = deleteKey(root, k);
    }
    total = (total * 31 + height(root)) % MOD;
    for (std::int64_t k = 0; k < N; ++k) {
        g_steps = 0;
        bool found = searchKey(root, k);
        total = (total * 31 + g_steps) % MOD;
        if (found) total = (total * 31 + k) % MOD;
    }
    std::cout << g_size << '\n' << total << '\n';
}
