#include <cstdint>
#include <iostream>
#include <vector>

const int VERTICES = 200000;
const int MOD = 65521;

int main() {
    std::vector<std::vector<int>> adj(VERTICES);
    std::vector<char> visited(VERTICES, 0);

    // Undirected edges, appended in the same order in every entry.
    for (int i = 0; i < VERTICES; ++i) {
        const int targets[5] = {(i + 1) % VERTICES, (i * 3 + 7) % VERTICES,
                                (i * 7 + 3) % VERTICES, (i * 13 + 29) % VERTICES,
                                (i * 31 + 101) % VERTICES};
        for (int t = 0; t < 5; ++t) {
            int j = targets[t];
            if (j != i) {
                adj[i].push_back(j);
                adj[j].push_back(i);
            }
        }
    }

    std::int64_t total = 0;
    std::int64_t visitedCount = 0;

    // BFS from 0: mark visited when enqueued, fold when dequeued.
    {
        std::vector<int> queue;
        visited[0] = 1;
        queue.push_back(0);
        std::size_t qh = 0;
        while (qh < queue.size()) {
            int cur = queue[qh];
            total = (total * 31 + (cur + 1)) % MOD;
            ++visitedCount;
            for (int nb : adj[cur]) {
                if (!visited[nb]) {
                    visited[nb] = 1;
                    queue.push_back(nb);
                }
            }
            ++qh;
        }
    }

    for (int i = 0; i < VERTICES; ++i) {
        visited[i] = 0;
    }

    // Iterative DFS from 0: mark visited on push, fold on pop;
    // neighbours are pushed in adj order, so they pop in reverse.
    {
        std::vector<int> stack;
        visited[0] = 1;
        stack.push_back(0);
        while (!stack.empty()) {
            int cur = stack.back();
            stack.pop_back();
            total = (total * 31 + (cur + 1)) % MOD;
            ++visitedCount;
            for (int nb : adj[cur]) {
                if (!visited[nb]) {
                    visited[nb] = 1;
                    stack.push_back(nb);
                }
            }
        }
    }

    for (int i = 0; i < VERTICES; ++i) {
        visited[i] = 0;
    }

    // Components pass: BFS (same queue discipline, no folding) from every
    // unvisited start node; fold the component count once at the end.
    std::int64_t components = 0;
    for (int s = 0; s < VERTICES; ++s) {
        if (!visited[s]) {
            ++components;
            std::vector<int> queue;
            visited[s] = 1;
            queue.push_back(s);
            std::size_t qh = 0;
            while (qh < queue.size()) {
                int cur = queue[qh];
                for (int nb : adj[cur]) {
                    if (!visited[nb]) {
                        visited[nb] = 1;
                        queue.push_back(nb);
                    }
                }
                ++qh;
            }
        }
    }
    total = (total * 31 + components) % MOD;

    std::cout << VERTICES << '\n' << total << '\n';
    return 0;
}
