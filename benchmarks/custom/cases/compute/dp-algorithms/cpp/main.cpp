#include <cstdint>
#include <iostream>
#include <vector>

static const std::int64_t MOD = 65521;

static std::uint64_t xs_next(std::uint64_t x) {
    std::uint64_t y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    return y;
}

int main() {
    std::int64_t total = 0;

    // Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
    {
        const std::int64_t WA = 701;
        std::uint64_t r = 555;
        std::vector<std::int64_t> sa(700);
        for (std::int64_t i = 0; i < 700; ++i) {
            r = xs_next(r);
            sa[i] = static_cast<std::int64_t>(r % 20);
        }
        std::vector<std::int64_t> ta(700);
        for (std::int64_t i = 0; i < 700; ++i) {
            r = xs_next(r);
            ta[i] = static_cast<std::int64_t>(r % 20);
        }
        std::vector<std::int64_t> dpA(WA * WA, 0);
        for (std::int64_t i = 1; i < WA; ++i) {
            for (std::int64_t j = 1; j < WA; ++j) {
                if (sa[i - 1] == ta[j - 1]) {
                    dpA[i * WA + j] = dpA[(i - 1) * WA + (j - 1)] + 1;
                } else {
                    std::int64_t best = dpA[(i - 1) * WA + j];
                    std::int64_t left = dpA[i * WA + (j - 1)];
                    if (left > best) { best = left; }
                    dpA[i * WA + j] = best;
                }
            }
        }
        total = (total * 31 + dpA[700 * WA + 700]) % MOD;
    }

    // Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
    {
        const std::int64_t WB = 401;
        std::uint64_t r = 555;
        std::vector<std::int64_t> ea(400);
        for (std::int64_t i = 0; i < 400; ++i) {
            r = xs_next(r);
            ea[i] = static_cast<std::int64_t>(r % 26);
        }
        std::vector<std::int64_t> eb(400);
        for (std::int64_t i = 0; i < 400; ++i) {
            r = xs_next(r);
            eb[i] = static_cast<std::int64_t>(r % 26);
        }
        std::vector<std::int64_t> dpB(WB * WB, 0);
        for (std::int64_t i = 0; i < WB; ++i) { dpB[i * WB + 0] = i; }
        for (std::int64_t j = 0; j < WB; ++j) { dpB[0 * WB + j] = j; }
        for (std::int64_t i = 1; i < WB; ++i) {
            for (std::int64_t j = 1; j < WB; ++j) {
                std::int64_t cost = 1;
                if (ea[i - 1] == eb[j - 1]) { cost = 0; }
                std::int64_t best = dpB[(i - 1) * WB + j] + 1;
                std::int64_t ins = dpB[i * WB + (j - 1)] + 1;
                if (ins < best) { best = ins; }
                std::int64_t sub = dpB[(i - 1) * WB + (j - 1)] + cost;
                if (sub < best) { best = sub; }
                dpB[i * WB + j] = best;
            }
        }
        total = (total * 31 + dpB[400 * WB + 400]) % MOD;
    }

    // Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
    {
        const std::int64_t WC = 3001;
        std::uint64_t r = 555;
        std::vector<std::int64_t> weights(300);
        std::vector<std::int64_t> values(300);
        for (std::int64_t i = 0; i < 300; ++i) {
            r = xs_next(r);
            weights[i] = 1 + static_cast<std::int64_t>(r % 50);
            r = xs_next(r);
            values[i] = 1 + static_cast<std::int64_t>(r % 100);
        }
        std::vector<std::int64_t> dpC(301 * WC, 0);
        for (std::int64_t i = 1; i < 301; ++i) {
            std::int64_t wi = weights[i - 1];
            std::int64_t vi = values[i - 1];
            for (std::int64_t cap = 0; cap < WC; ++cap) {
                if (wi <= cap) {
                    std::int64_t best = dpC[(i - 1) * WC + cap];
                    std::int64_t take = dpC[(i - 1) * WC + (cap - wi)] + vi;
                    if (take > best) { best = take; }
                    dpC[i * WC + cap] = best;
                } else {
                    dpC[i * WC + cap] = dpC[(i - 1) * WC + cap];
                }
            }
        }
        total = (total * 31 + dpC[300 * WC + 3000]) % MOD;
    }

    // Phase D: Floyd-Warshall, N = 110, flat N x N table.
    {
        const std::int64_t N = 110;
        const std::int64_t INF = 1000000000;
        std::uint64_t r = 555;
        std::vector<std::int64_t> dist(N * N, INF);
        for (std::int64_t i = 0; i < N; ++i) { dist[i * N + i] = 0; }
        for (std::int64_t i = 0; i < N; ++i) {
            std::int64_t targets[3] = {(i + 1) % N, (i * 7 + 3) % N, (i * 13 + 29) % N};
            for (int t = 0; t < 3; ++t) {
                std::int64_t j = targets[t];
                if (j != i) {
                    r = xs_next(r);
                    std::int64_t w = 1 + static_cast<std::int64_t>(r % 97);
                    if (w < dist[i * N + j]) { dist[i * N + j] = w; }
                }
            }
        }
        for (std::int64_t k = 0; k < N; ++k) {
            for (std::int64_t i = 0; i < N; ++i) {
                for (std::int64_t j = 0; j < N; ++j) {
                    std::int64_t cand = dist[i * N + k] + dist[k * N + j];
                    if (cand < dist[i * N + j]) { dist[i * N + j] = cand; }
                }
            }
        }
        for (std::int64_t i = 0; i < N; ++i) {
            total = (total * 31 + (dist[i] % MOD)) % MOD;
        }
    }

    std::cout << 4 << '\n' << total << '\n';
    return 0;
}
