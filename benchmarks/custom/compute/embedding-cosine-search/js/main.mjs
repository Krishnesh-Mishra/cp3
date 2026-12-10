// embedding-cosine-search (js entry) -- cosine top-10 search over a
// synthetic integer corpus. Run: node main.mjs
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>>27)%32)-16 stored as f64, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.

const DIM = 128;
const N = 8000;
const Q = 8;
const TOPK = 10;
const MOD = 1000000007;

const corpus = new Float64Array(N * DIM);
const queries = new Float64Array(Q * DIM);
const corpusNorms = new Float64Array(N);
const queryNorms = new Float64Array(Q);

let state = 424242;
for (let v = 0; v < N; v++) {
  let normSq = 0;
  for (let d = 0; d < DIM; d++) {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    const c = ((state >>> 27) % 32) - 16;
    corpus[v * DIM + d] = c;
    normSq += c * c;
  }
  corpusNorms[v] = normSq;
}
for (let q = 0; q < Q; q++) {
  let normSq = 0;
  for (let d = 0; d < DIM; d++) {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    const c = ((state >>> 27) % 32) - 16;
    queries[q * DIM + d] = c;
    normSq += c * c;
  }
  queryNorms[q] = normSq;
}

let h = 0;
for (let q = 0; q < Q; q++) {
  const topIdx = new Array(TOPK).fill(-1);
  const topScore = new Array(TOPK).fill(0);
  let count = 0;
  for (let idx = 0; idx < N; idx++) {
    let dot = 0.0;
    for (let d = 0; d < DIM; d++) {
      dot += corpus[idx * DIM + d] * queries[q * DIM + d];
    }
    const score = dot / Math.sqrt(corpusNorms[idx] * queryNorms[q]);
    let pos = count;
    for (let p = 0; p < count; p++) {
      if (score > topScore[p] || (score == topScore[p] && idx < topIdx[p])) {
        pos = p;
        break;
      }
    }
    if (pos < TOPK) {
      const upper = count < TOPK ? count : TOPK - 1;
      for (let p = upper; p > pos; p--) {
        topIdx[p] = topIdx[p - 1];
        topScore[p] = topScore[p - 1];
      }
      topIdx[pos] = idx;
      topScore[pos] = score;
      if (count < TOPK) count++;
    }
  }
  for (let r = 0; r < TOPK; r++) {
    h = (h * 31 + topIdx[r]) % MOD;
  }
}

console.log(h);
