// embedding-cosine-search (rust entry) -- cosine top-10 search over a
// synthetic integer corpus. Build: rustc -O main.rs -o embedding-cosine-search.exe
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>27)%32)-16 stored as f64, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.

const DIM: usize = 128;
const N: usize = 8000;
const Q: usize = 8;
const TOPK: usize = 10;
const MOD: i64 = 1000000007;

fn main() {
    let mut corpus: Vec<f64> = vec![0.0; N * DIM];
    let mut queries: Vec<f64> = vec![0.0; Q * DIM];
    let mut corpus_norms: Vec<i64> = vec![0; N];
    let mut query_norms: Vec<i64> = vec![0; Q];

    let mut state: u32 = 424242;
    for v in 0..N {
        let mut norm_sq: i64 = 0;
        for d in 0..DIM {
            state = state.wrapping_mul(1664525).wrapping_add(1013904223);
            let c: i64 = ((state >> 27) % 32) as i64 - 16;
            corpus[v * DIM + d] = c as f64;
            norm_sq += c * c;
        }
        corpus_norms[v] = norm_sq;
    }
    for q in 0..Q {
        let mut norm_sq: i64 = 0;
        for d in 0..DIM {
            state = state.wrapping_mul(1664525).wrapping_add(1013904223);
            let c: i64 = ((state >> 27) % 32) as i64 - 16;
            queries[q * DIM + d] = c as f64;
            norm_sq += c * c;
        }
        query_norms[q] = norm_sq;
    }

    let mut h: i64 = 0;
    for q in 0..Q {
        let mut top_idx: [i64; TOPK] = [-1; TOPK];
        let mut top_score: [f64; TOPK] = [0.0; TOPK];
        let mut count: usize = 0;
        for idx in 0..N {
            let mut dot: f64 = 0.0;
            for d in 0..DIM {
                dot += corpus[idx * DIM + d] * queries[q * DIM + d];
            }
            let score: f64 = dot / ((corpus_norms[idx] * query_norms[q]) as f64).sqrt();
            let mut pos: usize = count;
            for p in 0..count {
                if score > top_score[p] || (score == top_score[p] && (idx as i64) < top_idx[p]) {
                    pos = p;
                    break;
                }
            }
            if pos < TOPK {
                let upper: usize = if count < TOPK { count } else { TOPK - 1 };
                let mut p: usize = upper;
                while p > pos {
                    top_idx[p] = top_idx[p - 1];
                    top_score[p] = top_score[p - 1];
                    p -= 1;
                }
                top_idx[pos] = idx as i64;
                top_score[pos] = score;
                if count < TOPK {
                    count += 1;
                }
            }
        }
        for r in 0..TOPK {
            h = (h * 31 + top_idx[r]) % MOD;
        }
    }

    println!("{}", h);
}
