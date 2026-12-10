#include <cstdint>
#include <iostream>
#include <memory>

const std::int64_t RINGS = 250;
const std::int64_t NODES = 2000;
const std::int64_t STEPS = 3 * NODES + 7;
const std::int64_t MOD = 65521;

// C++ entry: `next` is a strong shared_ptr chain; the ring-closing
// back-edge is the head's weak `prev` pointer to the last node (the
// idiomatic weak back-edge, cf. parent-tree). A strong last->first
// edge would leak by design under shared_ptr. The walker wraps to
// the head handle it already holds when `next` is null at the last
// node, visiting exactly the same sequence as the strong-ring entries.
struct Node {
    std::int64_t id;
    std::int64_t val;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;

    Node(std::int64_t i, std::int64_t v) : id(i), val(v), next(nullptr), prev() {}
};

std::shared_ptr<Node> build(std::int64_t ring) {
    const std::int64_t first_id = ring * NODES;
    auto head = std::make_shared<Node>(first_id, first_id % 97);
    auto tail = head;
    for (std::int64_t pos = 1; pos < NODES; ++pos) {
        const std::int64_t id = ring * NODES + pos;
        auto node = std::make_shared<Node>(id, id % 97);
        node->prev = tail;
        tail->next = node;
        tail = node;
    }
    head->prev = tail;
    return head;
}

std::int64_t walk(const std::shared_ptr<Node>& head, std::int64_t total) {
    auto cur = head;
    for (std::int64_t step = 0; step < STEPS; ++step) {
        total = (total + cur->val) % MOD;
        cur = cur->next ? cur->next : head;
    }
    return total;
}

int main() {
    std::shared_ptr<Node> slot;
    std::int64_t total = 0;
    std::int64_t steps = 0;
    for (std::int64_t ring = 0; ring < RINGS; ++ring) {
        slot = build(ring);
        total = walk(slot, total);
        steps += STEPS;
        slot = nullptr;
    }
    std::cout << total << '\n' << steps << '\n';
}
