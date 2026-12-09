#include <cstdint>
#include <iostream>
#include <vector>

const int N = 200000;
const int OPS = 300000;
const int MOD = 65521;

struct Elem {
    std::int64_t id;
    Elem* parent;
    std::int64_t rank;
};

std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

Elem* find(Elem* x0) {
    Elem* x = x0;
    while (x->parent != x) {
        x->parent = x->parent->parent;
        x = x->parent;
    }
    return x;
}

void unite(Elem* a, Elem* b) {
    Elem* ra = find(a);
    Elem* rb = find(b);
    if (ra == rb) return;
    if (ra->rank < rb->rank) {
        Elem* t = ra;
        ra = rb;
        rb = t;
    }
    rb->parent = ra;
    if (ra->rank == rb->rank) {
        ra->rank += 1;
    }
}

int main() {
    std::vector<Elem*> elems;
    elems.reserve(N);
    for (int i = 0; i < N; ++i) {
        Elem* node = new Elem{i, nullptr, 0};
        node->parent = node;
        elems.push_back(node);
    }

    std::uint64_t r = 12345;
    for (int op = 0; op < OPS; ++op) {
        r = xs_next(r);
        std::uint64_t a = r % N;
        r = xs_next(r);
        std::uint64_t b = r % N;
        unite(elems[a], elems[b]);
    }

    std::vector<char> seen(N, 0);
    std::int64_t components = 0;
    std::int64_t total = 0;
    for (int i = 0; i < N; ++i) {
        Elem* root = find(elems[i]);
        total = (total * 31 + (root->id + 1)) % MOD;
        if (!seen[root->id]) {
            seen[root->id] = 1;
            components += 1;
        }
    }
    std::cout << components << '\n' << total << '\n';
}
