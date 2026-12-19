#include <cstdint>
#include <iostream>

const int NODES = 500000;
const int PASSES = 4;
const int MOD = 65521;

struct Node {
    std::int32_t value;
    Node* next;
};

Node* build() {
    Node* head = nullptr;
    Node* tail = nullptr;
    for (int i = 0; i < NODES; ++i) {
        Node* node = new Node{((i * 31 + 7) % 10007) + 1, nullptr};
        if (tail == nullptr) {
            head = node;
        } else {
            tail->next = node;
        }
        tail = node;
    }
    return head;
}

std::int32_t fold(Node* head) {
    std::int32_t hash = 0;
    Node* cur = head;
    while (cur != nullptr) {
        hash = (hash * 31 + cur->value) % MOD;
        cur = cur->next;
    }
    return hash;
}

Node* reverse(Node* head) {
    Node* prev = nullptr;
    Node* cur = head;
    while (cur != nullptr) {
        Node* next = cur->next;
        cur->next = prev;
        prev = cur;
        cur = next;
    }
    return prev;
}

int main() {
    Node* head = build();
    std::int32_t total = 0;
    for (int pass = 0; pass < PASSES; ++pass) {
        total = (total * 31 + fold(head)) % MOD;
        head = reverse(head);
        total = (total * 31 + fold(head)) % MOD;
    }
    std::cout << NODES << '\n' << total << '\n';
}
