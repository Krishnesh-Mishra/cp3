// embedding-cosine-search (cpp entry) -- cosine top-10 search over a
// synthetic integer corpus. Build: g++ -std=c++20 -O2 -o embedding-cosine-search.exe main.cpp
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>27)%32)-16 stored as double, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.

#include <cstdint>
#include <cmath>
#include <iostream>
#include <vector>

static constexpr int DIM = 128;
static constexpr int N = 8000;
static constexpr int Q = 8;
static constexpr int TOPK = 10;
static constexpr std::int64_t MOD = 1000000007;

int main() {
    std::vector<double> corpus(static_cast<std::size_t>(N * DIM));
    std::vector<double> queries(static_cast<std::size_t>(Q * DIM));
    std::vector<std::int64_t> corpus_norms(N);
    std::vector<std::int64_t> query_norms(Q);

    std::uint32_t state = 424242u;
    for (int v = 0; v < N; ++v) {
        std::int64_t norm_sq = 0;
        for (int d = 0; d < DIM; ++d) {
            state = state * 1664525u + 1013904223u;
            const std::int64_t c = static_cast<std::int64_t>((state >> 27) % 32) - 16;
            corpus[v * DIM + d] = static_cast<double>(c);
            norm_sq += c * c;
        }
        corpus_norms[v] = norm_sq;
    }
    for (int q = 0; q < Q; ++q) {
        std::int64_t norm_sq = 0;
        for (int d = 0; d < DIM; ++d) {
            state = state * 1664525u + 1013904223u;
            const std::int64_t c = static_cast<std::int64_t>((state >> 27) % 32) - 16;
            queries[q * DIM + d] = static_cast<double>(c);
            norm_sq += c * c;
        }
        query_norms[q] = norm_sq;
    }

    std::int64_t h = 0;
    for (int q = 0; q < Q; ++q) {
        std::int64_t top_idx[TOPK];
        double top_score[TOPK];
        for (int r = 0; r < TOPK; ++r) {
            top_idx[r] = -1;
            top_score[r] = 0.0;
        }
        int count = 0;
        for (int idx = 0; idx < N; ++idx) {
            double dot = 0.0;
            for (int d = 0; d < DIM; ++d) {
                dot += corpus[idx * DIM + d] * queries[q * DIM + d];
            }
            const double score = dot / std::sqrt(static_cast<double>(corpus_norms[idx] * query_norms[q]));
            int pos = count;
            for (int p = 0; p < count; ++p) {
                if (score > top_score[p] || (score == top_score[p] && idx < top_idx[p])) {
                    pos = p;
                    break;
                }
            }
            if (pos < TOPK) {
                const int upper = count < TOPK ? count : TOPK - 1;
                for (int p = upper; p > pos; --p) {
                    top_idx[p] = top_idx[p - 1];
                    top_score[p] = top_score[p - 1];
                }
                top_idx[pos] = idx;
                top_score[pos] = score;
                if (count < TOPK) ++count;
            }
        }
        for (int r = 0; r < TOPK; ++r) {
            h = (h * 31 + top_idx[r]) % MOD;
        }
    }

    std::cout << h << "\n";
    return 0;
}
