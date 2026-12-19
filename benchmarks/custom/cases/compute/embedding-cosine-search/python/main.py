"""embedding-cosine-search (python entry) -- cosine top-10 search over a
synthetic integer corpus.

Run: python main.py

Identical workload in every language: DIM=128, N=8000 corpus vectors,
Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
component = ((state>>27)%32)-16 stored as float, exact integer normSq,
score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
(score desc, tie lower index first), fold rank indices into h. See
../README.md for why the component uses the top five bits. Plain lists
of floats/ints; no library vector operations.
"""

import math

DIM = 128
N = 8000
Q = 8
TOPK = 10
MOD = 1000000007


def main():
    corpus = [0.0] * (N * DIM)
    queries = [0.0] * (Q * DIM)
    corpus_norms = [0] * N
    query_norms = [0] * Q

    state = 424242
    for v in range(N):
        norm_sq = 0
        for d in range(DIM):
            state = (1664525 * state + 1013904223) & 0xFFFFFFFF
            c = ((state >> 27) % 32) - 16
            corpus[v * DIM + d] = float(c)
            norm_sq += c * c
        corpus_norms[v] = norm_sq
    for q in range(Q):
        norm_sq = 0
        for d in range(DIM):
            state = (1664525 * state + 1013904223) & 0xFFFFFFFF
            c = ((state >> 27) % 32) - 16
            queries[q * DIM + d] = float(c)
            norm_sq += c * c
        query_norms[q] = norm_sq

    h = 0
    for q in range(Q):
        top_idx = [-1] * TOPK
        top_score = [0.0] * TOPK
        count = 0
        for idx in range(N):
            dot = 0.0
            for d in range(DIM):
                dot += corpus[idx * DIM + d] * queries[q * DIM + d]
            score = dot / math.sqrt(float(corpus_norms[idx] * query_norms[q]))
            pos = count
            for p in range(count):
                if score > top_score[p] or (score == top_score[p] and idx < top_idx[p]):
                    pos = p
                    break
            if pos < TOPK:
                upper = count if count < TOPK else TOPK - 1
                for p in range(upper, pos, -1):
                    top_idx[p] = top_idx[p - 1]
                    top_score[p] = top_score[p - 1]
                top_idx[pos] = idx
                top_score[pos] = score
                if count < TOPK:
                    count += 1
        for r in range(TOPK):
            h = (h * 31 + top_idx[r]) % MOD

    print(h)


if __name__ == "__main__":
    main()
