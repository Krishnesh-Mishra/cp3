import std;
import math;

// embedding-cosine-search (goose entry) -- cosine top-10 search over a
// synthetic integer corpus. Flat f64[>..] arrays filled by push in
// generation order (the spectral-norm pattern).
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>27)%32)-16 stored as f64, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.
//
// The LCG state is kept in i64 modulo 2^32 (1664525 * state fits in i64:
// state < 2^32, so the product is < 7.2e15), and the top five bits are
// taken by division by 2^27, which is >>27 for this non-negative state.

fn main() {
    var corpus: f64[>..] = [];
    var queries: f64[>..] = [];
    var corpus_norms: i64[>..] = [];
    var query_norms: i64[>..] = [];

    var state: i64 = 424242;
    for v in 8000 {
        var norm_sq: i64 = 0;
        for d in 128 {
            state = (1664525 * state + 1013904223) % 4294967296;
            let c: i64 = ((state / 134217728) % 32) - 16;
            corpus.push(c as f64);
            norm_sq = norm_sq + c * c;
        }
        corpus_norms.push(norm_sq);
    }
    for q in 8 {
        var norm_sq: i64 = 0;
        for d in 128 {
            state = (1664525 * state + 1013904223) % 4294967296;
            let c: i64 = ((state / 134217728) % 32) - 16;
            queries.push(c as f64);
            norm_sq = norm_sq + c * c;
        }
        query_norms.push(norm_sq);
    }

    var top_idx: i64[>..] = [];
    var top_score: f64[>..] = [];
    for r in 10 {
        top_idx.push(-1);
        top_score.push(0.0);
    }

    var h: i64 = 0;
    for q in 8 {
        for r in 10 {
            top_idx[r] = -1;
            top_score[r] = 0.0;
        }
        var count: i64 = 0;
        for idx in 8000 {
            var dot: f64 = 0.0;
            for d in 128 {
                dot = dot + corpus[idx * 128 + d] * queries[q * 128 + d];
            }
            let score: f64 = dot / sqrt((corpus_norms[idx] * query_norms[q]) as f64);
            var pos: i64 = count;
            var p: i64 = 0;
            while p < count {
                if score > top_score[p] || (score == top_score[p] && idx < top_idx[p]) {
                    pos = p;
                    p = count;
                } else {
                    p = p + 1;
                }
            }
            if pos < 10 {
                var upper: i64 = 9;
                if count < 10 {
                    upper = count;
                }
                var s: i64 = upper;
                while s > pos {
                    top_idx[s] = top_idx[s - 1];
                    top_score[s] = top_score[s - 1];
                    s = s - 1;
                }
                top_idx[pos] = idx;
                top_score[pos] = score;
                if count < 10 {
                    count = count + 1;
                }
            }
        }
        for r in 10 {
            h = (h * 31 + top_idx[r]) % 1000000007;
        }
    }

    print(h);
}
