#include <cstdint>
#include <iostream>
#include <vector>

const int VERTICES = 50000;
const int MOD = 65521;

struct Node {
    std::int64_t id;
    std::vector<Node*> adj;
    bool visited;
};

int main() {
    std::vector<Node*> nodes;
    nodes.reserve(VERTICES);
    for (int i = 0; i < VERTICES; ++i) {
        nodes.push_back(new Node{i, {}, false});
    }

    for (int i = 0; i < VERTICES; ++i) {
        Node* a = nodes[i];
        const int targets[4] = {(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                                (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES};
        for (int t = 0; t < 4; ++t) {
            int j = targets[t];
            if (j != i) {
                Node* b = nodes[j];
                a->adj.push_back(b);
                b->adj.push_back(a);
            }
        }
    }

    std::int64_t total = 0;
    std::int64_t visitedCount = 0;

    // BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
    {
        std::vector<Node*> queue;
        Node* root = nodes[0];
        root->visited = true;
        queue.push_back(root);
        std::size_t qh = 0;
        while (qh < queue.size()) {
            Node* cur = queue[qh];
            total = (total * 31 + (cur->id + 1)) % MOD;
            ++visitedCount;
            for (Node* nb : cur->adj) {
                if (!nb->visited) {
                    nb->visited = true;
                    queue.push_back(nb);
                }
            }
            ++qh;
        }
    }

    for (Node* n : nodes) {
        n->visited = false;
    }

    // Iterative DFS from nodes[0]: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    {
        std::vector<Node*> stack;
        Node* root = nodes[0];
        root->visited = true;
        stack.push_back(root);
        while (!stack.empty()) {
            Node* cur = stack.back();
            stack.pop_back();
            total = (total * 31 + (cur->id + 1)) % MOD;
            ++visitedCount;
            for (Node* nb : cur->adj) {
                if (!nb->visited) {
                    nb->visited = true;
                    stack.push_back(nb);
                }
            }
        }
    }

    std::cout << VERTICES << '\n' << total << '\n';
    return 0;
}
