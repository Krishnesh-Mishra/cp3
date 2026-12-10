// embedding-cosine-search (java entry) -- cosine top-10 search over a
// synthetic integer corpus.
//
// Identical workload in every language: DIM=128, N=8000 corpus vectors,
// Q=8 queries after the corpus, LCG32 seed 424242 a=1664525 c=1013904223,
// component = ((state>>27)%32)-16 stored as double, exact integer normSq,
// score = dot/sqrt(normSqV*normSqQ), hand-written top-10 insertion
// (score desc, tie lower index first), fold rank indices into h. See
// ../README.md for why the component uses the top five bits.

public class Main {
    private static final int DIM = 128;
    private static final int N = 8000;
    private static final int Q = 8;
    private static final int TOPK = 10;
    private static final long MOD = 1000000007L;

    public static void main(String[] args) {
        double[] corpus = new double[N * DIM];
        double[] queries = new double[Q * DIM];
        long[] corpusNorms = new long[N];
        long[] queryNorms = new long[Q];

        long state = 424242L;
        for (int v = 0; v < N; v++) {
            long normSq = 0;
            for (int d = 0; d < DIM; d++) {
                state = (1664525L * state + 1013904223L) & 0xffffffffL;
                long c = ((state >> 27) % 32) - 16;
                corpus[v * DIM + d] = (double) c;
                normSq += c * c;
            }
            corpusNorms[v] = normSq;
        }
        for (int q = 0; q < Q; q++) {
            long normSq = 0;
            for (int d = 0; d < DIM; d++) {
                state = (1664525L * state + 1013904223L) & 0xffffffffL;
                long c = ((state >> 27) % 32) - 16;
                queries[q * DIM + d] = (double) c;
                normSq += c * c;
            }
            queryNorms[q] = normSq;
        }

        long h = 0;
        for (int q = 0; q < Q; q++) {
            long[] topIdx = new long[TOPK];
            double[] topScore = new double[TOPK];
            for (int r = 0; r < TOPK; r++) {
                topIdx[r] = -1;
            }
            int count = 0;
            for (int idx = 0; idx < N; idx++) {
                double dot = 0.0;
                for (int d = 0; d < DIM; d++) {
                    dot += corpus[idx * DIM + d] * queries[q * DIM + d];
                }
                double score = dot / Math.sqrt((double) (corpusNorms[idx] * queryNorms[q]));
                int pos = count;
                for (int p = 0; p < count; p++) {
                    if (score > topScore[p] || (score == topScore[p] && idx < topIdx[p])) {
                        pos = p;
                        break;
                    }
                }
                if (pos < TOPK) {
                    int upper = count < TOPK ? count : TOPK - 1;
                    for (int p = upper; p > pos; p--) {
                        topIdx[p] = topIdx[p - 1];
                        topScore[p] = topScore[p - 1];
                    }
                    topIdx[pos] = idx;
                    topScore[pos] = score;
                    if (count < TOPK) count++;
                }
            }
            for (int r = 0; r < TOPK; r++) {
                h = (h * 31 + topIdx[r]) % MOD;
            }
        }

        System.out.println(h);
    }
}
