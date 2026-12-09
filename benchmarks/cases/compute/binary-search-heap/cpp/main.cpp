#include <cstdint>
#include <iostream>
#include <vector>

const int SORTED_N = 500000;
const int SEARCHES = 200000;
const int HEAP_N = 200000;
const int VERTICES = 20000;
const std::int64_t MOD = 65521;
const std::int64_t INF = 1000000000;

std::uint64_t xs_next(std::uint64_t x) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

// Hand-written 0-indexed max-heap over a plain array: parent (i-1)/2,
// children 2i+1 and 2i+2. The backing vector's size is the heap size.
void heapPushMax(std::vector<std::int64_t>& heap, std::int64_t v) {
    heap.push_back(v);
    std::size_t i = heap.size() - 1;
    while (i > 0) {
        std::size_t p = (i - 1) / 2;
        if (heap[p] >= heap[i]) break;
        std::int64_t t = heap[p];
        heap[p] = heap[i];
        heap[i] = t;
        i = p;
    }
}

std::int64_t heapPopMax(std::vector<std::int64_t>& heap) {
    std::int64_t result = heap[0];
    std::int64_t last = heap.back();
    heap.pop_back();
    if (!heap.empty()) {
        heap[0] = last;
        std::size_t i = 0;
        while (true) {
            std::size_t left = 2 * i + 1;
            std::size_t right = 2 * i + 2;
            std::size_t largest = i;
            if (left < heap.size() && heap[left] > heap[largest]) largest = left;
            if (right < heap.size() && heap[right] > heap[largest]) largest = right;
            if (largest == i) break;
            std::int64_t t = heap[i];
            heap[i] = heap[largest];
            heap[largest] = t;
            i = largest;
        }
    }
    return result;
}

struct MinEntry {
    std::int64_t dist;
    std::int64_t node;
};

// Hand-written min-heap of (dist, node) pairs in two parallel arrays,
// compared by dist first and then by node id.
bool pqLess(const std::vector<std::int64_t>& hd, const std::vector<std::int64_t>& hn,
            std::size_t a, std::size_t b) {
    if (hd[a] != hd[b]) return hd[a] < hd[b];
    return hn[a] < hn[b];
}

void pqPushMin(std::vector<std::int64_t>& hd, std::vector<std::int64_t>& hn,
               std::int64_t d, std::int64_t u) {
    hd.push_back(d);
    hn.push_back(u);
    std::size_t i = hd.size() - 1;
    while (i > 0) {
        std::size_t p = (i - 1) / 2;
        if (!pqLess(hd, hn, i, p)) break;
        std::int64_t td = hd[p];
        hd[p] = hd[i];
        hd[i] = td;
        std::int64_t tn = hn[p];
        hn[p] = hn[i];
        hn[i] = tn;
        i = p;
    }
}

MinEntry pqPopMin(std::vector<std::int64_t>& hd, std::vector<std::int64_t>& hn) {
    MinEntry result{hd[0], hn[0]};
    std::int64_t lastD = hd.back();
    std::int64_t lastN = hn.back();
    hd.pop_back();
    hn.pop_back();
    if (!hd.empty()) {
        hd[0] = lastD;
        hn[0] = lastN;
        std::size_t i = 0;
        while (true) {
            std::size_t left = 2 * i + 1;
            std::size_t right = 2 * i + 2;
            std::size_t smallest = i;
            if (left < hd.size() && pqLess(hd, hn, left, smallest)) smallest = left;
            if (right < hd.size() && pqLess(hd, hn, right, smallest)) smallest = right;
            if (smallest == i) break;
            std::int64_t td = hd[i];
            hd[i] = hd[smallest];
            hd[smallest] = td;
            std::int64_t tn = hn[i];
            hn[i] = hn[smallest];
            hn[smallest] = tn;
            i = smallest;
        }
    }
    return result;
}

int main() {
    // Phase 1: even keys 0, 2, ..., 999998, then hand binary searches
    // over the xorshift64 stream seeded with 777.
    std::vector<std::int64_t> arr(SORTED_N);
    for (int i = 0; i < SORTED_N; ++i) {
        arr[(std::size_t)i] = (std::int64_t)i * 2;
    }
    std::int64_t total = 0;
    std::uint64_t state = 777;
    for (int s = 0; s < SEARCHES; ++s) {
        state = xs_next(state);
        std::int64_t target = (std::int64_t)(state % 1000000);
        std::int64_t lo = 0;
        std::int64_t hi = SORTED_N - 1;
        std::int64_t found = -1;
        while (lo <= hi) {
            std::int64_t mid = (lo + hi) / 2;
            std::int64_t mv = arr[(std::size_t)mid];
            if (mv == target) {
                found = mid;
                break;
            } else if (mv < target) {
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        total = (total * 31 + (found + 1)) % MOD;
    }

    // Phase 2: continue the same stream; push 200000 values into the
    // hand max-heap, then pop them all in descending order.
    std::vector<std::int64_t> heap;
    for (int h = 0; h < HEAP_N; ++h) {
        state = xs_next(state);
        heapPushMax(heap, (std::int64_t)(state % 1000000));
    }
    for (int h = 0; h < HEAP_N; ++h) {
        std::int64_t v = heapPopMax(heap);
        total = (total * 31 + (v % MOD)) % MOD;
    }

    // Phase 3: directed graph built from a fresh stream seeded with
    // 4242, then Dijkstra from node 0 driven by the hand min-heap.
    std::vector<std::vector<std::int64_t>> adjTo(VERTICES);
    std::vector<std::vector<std::int64_t>> adjW(VERTICES);
    std::uint64_t gs = 4242;
    for (int i = 0; i < VERTICES; ++i) {
        std::int64_t targets[4] = {(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                                   (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES};
        for (int t = 0; t < 4; ++t) {
            std::int64_t j = targets[t];
            if (j != i) {
                gs = xs_next(gs);
                std::int64_t w = 1 + (std::int64_t)(gs % 97);
                adjTo[(std::size_t)i].push_back(j);
                adjW[(std::size_t)i].push_back(w);
            }
        }
    }

    std::vector<std::int64_t> dist(VERTICES, INF);
    dist[0] = 0;
    std::vector<char> visited((std::size_t)VERTICES, 0);

    std::vector<std::int64_t> pqD;
    std::vector<std::int64_t> pqN;
    pqPushMin(pqD, pqN, 0, 0);
    while (!pqD.empty()) {
        MinEntry e = pqPopMin(pqD, pqN);
        std::int64_t d = e.dist;
        std::int64_t u = e.node;
        if (d > dist[(std::size_t)u] || visited[(std::size_t)u]) continue;
        visited[(std::size_t)u] = 1;
        total = (total * 31 + (d % MOD)) % MOD;
        const std::vector<std::int64_t>& tos = adjTo[(std::size_t)u];
        const std::vector<std::int64_t>& ws = adjW[(std::size_t)u];
        for (std::size_t k = 0; k < tos.size(); ++k) {
            std::int64_t v = tos[k];
            std::int64_t nd = d + ws[k];
            if (nd < dist[(std::size_t)v]) {
                dist[(std::size_t)v] = nd;
                pqPushMin(pqD, pqN, nd, v);
            }
        }
    }

    std::cout << VERTICES << '\n' << total << '\n';
}
