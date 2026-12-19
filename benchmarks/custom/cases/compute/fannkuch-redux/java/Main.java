public class Main {
    static final int N = 11;
    static final int MOD = 65521;

    public static void main(String[] args) {
        long[] perm = new long[N];
        for (int i = 0; i < N; ++i) {
            perm[i] = i + 1;
        }
        long[] temp = new long[N];
        long[] count = new long[N + 1];
        for (int m = 1; m <= N; ++m) {
            count[m] = m;
        }
        long fact = 1;
        for (int i = 2; i <= N; ++i) {
            fact *= i;
        }
        long max_flips = 0;
        long total = 0;
        for (long p = 0; p < fact; ++p) {
            for (int i = 0; i < N; ++i) {
                temp[i] = perm[i];
            }
            long flips = 0;
            while (temp[0] != 1) {
                int k = (int) temp[0];
                int lo = 0;
                int hi = k - 1;
                while (lo < hi) {
                    long t = temp[lo];
                    temp[lo] = temp[hi];
                    temp[hi] = t;
                    ++lo;
                    --hi;
                }
                ++flips;
            }
            if (flips > max_flips) {
                max_flips = flips;
            }
            if (p % 2 == 0) {
                total = (total * 31 + flips) % MOD;
            } else {
                total = ((total * 31 - flips) % MOD + MOD) % MOD;
            }
            if (p + 1 < fact) {
                int m = 2;
                while (m <= N) {
                    long first = perm[0];
                    for (int j = 0; j < m - 1; ++j) {
                        perm[j] = perm[j + 1];
                    }
                    perm[m - 1] = first;
                    if (count[m] > 1) {
                        count[m]--;
                        break;
                    }
                    count[m] = m;
                    ++m;
                }
            }
        }
        System.out.println(max_flips);
        System.out.println(total);
    }
}
