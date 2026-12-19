#include <cstdint>
#include <iostream>
#include <vector>

const int N = 100000;
const int MAXLVL = 12;
const int MOD = 65521;

struct Node {
    std::int64_t key;
    std::vector<Node*> forward;

    Node(std::int64_t key_, int level) : key(key_), forward(level, nullptr) {}
};

Node* head = new Node(-1, MAXLVL);
std::int64_t size = 0;
std::int64_t total = 0;

int levelOf(std::int64_t key) {
    std::uint64_t z = static_cast<std::uint64_t>(key + 1) * 2654435761ULL % 4294967296ULL;
    int level = 1;
    while (z >= 2147483648ULL && level < MAXLVL) {
        ++level;
        z = (z << 1) % 4294967296ULL;
    }
    return level;
}

void descent(std::int64_t key, Node* update[]) {
    Node* cur = head;
    for (int lvl = MAXLVL - 1; lvl >= 0; --lvl) {
        while (cur->forward[lvl] != nullptr && cur->forward[lvl]->key < key) {
            cur = cur->forward[lvl];
        }
        update[lvl] = cur;
    }
}

void insert(std::int64_t key) {
    Node* update[MAXLVL];
    descent(key, update);
    int lev = levelOf(key);
    Node* node = new Node(key, lev);
    for (int lvl = 0; lvl < lev; ++lvl) {
        node->forward[lvl] = update[lvl]->forward[lvl];
        update[lvl]->forward[lvl] = node;
    }
    ++size;
}

void remove(std::int64_t key) {
    Node* update[MAXLVL];
    descent(key, update);
    Node* found = update[0]->forward[0];
    if (found != nullptr && found->key == key) {
        int lev = levelOf(key);
        for (int lvl = 0; lvl < lev; ++lvl) {
            update[lvl]->forward[lvl] = found->forward[lvl];
        }
        --size;
    }
}

void search(std::int64_t key) {
    Node* cur = head;
    std::int64_t steps = 0;
    for (int lvl = MAXLVL - 1; lvl >= 0; --lvl) {
        while (cur->forward[lvl] != nullptr && cur->forward[lvl]->key <= key) {
            cur = cur->forward[lvl];
            ++steps;
        }
    }
    total = (total * 31 + steps) % MOD;
    if (cur->key == key) {
        total = (total * 31 + 1) % MOD;
    }
}

int main() {
    for (std::int64_t key = 0; key < N; ++key) {
        insert(key);
    }
    for (std::int64_t key = 0; key < N; ++key) {
        search(key);
    }
    for (std::int64_t key = 0; key < N; key += 2) {
        remove(key);
    }
    for (std::int64_t key = 0; key < N; ++key) {
        search(key);
    }
    std::cout << size << '\n' << total << '\n';
}
