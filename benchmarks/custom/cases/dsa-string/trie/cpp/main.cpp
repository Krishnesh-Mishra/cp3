#include <cstdint>
#include <iostream>

const int WORDS = 50000;
const int LEN = 8;
const int MOD = 65521;

struct Node {
    std::int64_t ch;
    Node* child;
    Node* sibling;
    bool terminal;
};

std::uint64_t xsNext(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

Node* findChild(Node* start, std::int64_t code) {
    Node* cur = start;
    while (cur != nullptr) {
        if (cur->ch == code) return cur;
        cur = cur->sibling;
    }
    return nullptr;
}

void appendChild(Node* parent, Node* node) {
    if (parent->child == nullptr) {
        parent->child = node;
        return;
    }
    Node* cur = parent->child;
    while (cur->sibling != nullptr) {
        cur = cur->sibling;
    }
    cur->sibling = node;
}

int main() {
    Node* root = new Node{-1, nullptr, nullptr, false};
    std::int64_t nodeCount = 0;

    std::uint64_t r = 12345;
    for (int w = 0; w < WORDS; ++w) {
        Node* cur = root;
        Node* finalNode = root;
        for (int p = 0; p < LEN; ++p) {
            r = xsNext(r);
            std::int64_t code = static_cast<std::int64_t>(r % 26);
            Node* found = findChild(cur->child, code);
            if (found != nullptr) {
                cur = found;
            } else {
                Node* node = new Node{code, nullptr, nullptr, false};
                ++nodeCount;
                appendChild(cur, node);
                cur = node;
            }
            finalNode = cur;
        }
        finalNode->terminal = true;
    }

    std::int64_t total = 0;

    r = 12345;
    for (int w = 0; w < WORDS; ++w) {
        Node* cur = root;
        bool alive = true;
        std::int64_t lastCode = 0;
        for (int p = 0; p < LEN; ++p) {
            r = xsNext(r);
            std::int64_t code = static_cast<std::int64_t>(r % 26);
            lastCode = code;
            if (alive) {
                Node* found = findChild(cur->child, code);
                if (found != nullptr) {
                    cur = found;
                } else {
                    alive = false;
                }
            }
        }
        bool foundWord = alive && cur->terminal;
        total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
        total = (total * 31 + lastCode) % MOD;
    }

    r = 12345;
    for (int w = 0; w < WORDS; ++w) {
        Node* cur = root;
        bool alive = true;
        std::int64_t lastCode = 0;
        for (int p = 0; p < LEN; ++p) {
            r = xsNext(r);
            std::int64_t code = static_cast<std::int64_t>(r % 26);
            if (p == LEN - 1) code = (code + 1) % 26;
            lastCode = code;
            if (alive) {
                Node* found = findChild(cur->child, code);
                if (found != nullptr) {
                    cur = found;
                } else {
                    alive = false;
                }
            }
        }
        bool foundWord = alive && cur->terminal;
        total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
        total = (total * 31 + lastCode) % MOD;
    }

    std::cout << nodeCount << '\n' << total << '\n';
}
