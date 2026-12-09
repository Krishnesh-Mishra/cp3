public class Main {
    static final long MOD = 65521;

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    public static void main(String[] args) {
        long total = 0;

        // Phase A: LCS, 700 x 700 strings, 701 x 701 flat table.
        {
            final int WA = 701;
            long r = 555;
            long[] sa = new long[700];
            for (int i = 0; i < 700; ++i) {
                r = xsNext(r);
                sa[i] = Long.remainderUnsigned(r, 20);
            }
            long[] ta = new long[700];
            for (int i = 0; i < 700; ++i) {
                r = xsNext(r);
                ta[i] = Long.remainderUnsigned(r, 20);
            }
            long[] dpA = new long[WA * WA];
            for (int i = 1; i < WA; ++i) {
                for (int j = 1; j < WA; ++j) {
                    if (sa[i - 1] == ta[j - 1]) {
                        dpA[i * WA + j] = dpA[(i - 1) * WA + (j - 1)] + 1;
                    } else {
                        long best = dpA[(i - 1) * WA + j];
                        long left = dpA[i * WA + (j - 1)];
                        if (left > best) { best = left; }
                        dpA[i * WA + j] = best;
                    }
                }
            }
            total = (total * 31 + dpA[700 * WA + 700]) % MOD;
        }

        // Phase B: edit distance, 400 x 400 strings, 401 x 401 flat table.
        {
            final int WB = 401;
            long r = 555;
            long[] ea = new long[400];
            for (int i = 0; i < 400; ++i) {
                r = xsNext(r);
                ea[i] = Long.remainderUnsigned(r, 26);
            }
            long[] eb = new long[400];
            for (int i = 0; i < 400; ++i) {
                r = xsNext(r);
                eb[i] = Long.remainderUnsigned(r, 26);
            }
            long[] dpB = new long[WB * WB];
            for (int i = 0; i < WB; ++i) { dpB[i * WB + 0] = i; }
            for (int j = 0; j < WB; ++j) { dpB[0 * WB + j] = j; }
            for (int i = 1; i < WB; ++i) {
                for (int j = 1; j < WB; ++j) {
                    long cost = 1;
                    if (ea[i - 1] == eb[j - 1]) { cost = 0; }
                    long best = dpB[(i - 1) * WB + j] + 1;
                    long ins = dpB[i * WB + (j - 1)] + 1;
                    if (ins < best) { best = ins; }
                    long sub = dpB[(i - 1) * WB + (j - 1)] + cost;
                    if (sub < best) { best = sub; }
                    dpB[i * WB + j] = best;
                }
            }
            total = (total * 31 + dpB[400 * WB + 400]) % MOD;
        }

        // Phase C: knapsack, 300 items, capacity 3000, 301 x 3001 flat table.
        {
            final int WC = 3001;
            long r = 555;
            long[] weights = new long[300];
            long[] values = new long[300];
            for (int i = 0; i < 300; ++i) {
                r = xsNext(r);
                weights[i] = 1 + Long.remainderUnsigned(r, 50);
                r = xsNext(r);
                values[i] = 1 + Long.remainderUnsigned(r, 100);
            }
            long[] dpC = new long[301 * WC];
            for (int i = 1; i < 301; ++i) {
                long wi = weights[i - 1];
                long vi = values[i - 1];
                for (int cap = 0; cap < WC; ++cap) {
                    if (wi <= cap) {
                        long best = dpC[(i - 1) * WC + cap];
                        long take = dpC[(i - 1) * WC + (cap - (int) wi)] + vi;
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
            final int N = 110;
            final long INF = 1000000000;
            long r = 555;
            long[] dist = new long[N * N];
            for (int idx = 0; idx < dist.length; ++idx) { dist[idx] = INF; }
            for (int i = 0; i < N; ++i) { dist[i * N + i] = 0; }
            for (int i = 0; i < N; ++i) {
                int[] targets = {(i + 1) % N, (i * 7 + 3) % N, (i * 13 + 29) % N};
                for (int t = 0; t < targets.length; ++t) {
                    int j = targets[t];
                    if (j != i) {
                        r = xsNext(r);
                        long w = 1 + Long.remainderUnsigned(r, 97);
                        if (w < dist[i * N + j]) { dist[i * N + j] = w; }
                    }
                }
            }
            for (int k = 0; k < N; ++k) {
                for (int i = 0; i < N; ++i) {
                    for (int j = 0; j < N; ++j) {
                        long cand = dist[i * N + k] + dist[k * N + j];
                        if (cand < dist[i * N + j]) { dist[i * N + j] = cand; }
                    }
                }
            }
            for (int i = 0; i < N; ++i) {
                total = (total * 31 + (dist[i] % MOD)) % MOD;
            }
        }

        System.out.println(4);
        System.out.println(total);
    }
}
