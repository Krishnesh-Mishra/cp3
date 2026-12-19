public class Main {
    static final int LEN = 500_000;
    static final int PATLEN = 16;
    static final int MOD = 65521;

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    public static void main(String[] args) {
        long r = 86420;
        int[] text = new int[LEN];
        for (int i = 0; i < LEN; ++i) {
            r = xsNext(r);
            text[i] = (int) Long.remainderUnsigned(r, 4);
        }

        int[] pattern = new int[PATLEN];
        for (int p = 0; p < PATLEN; ++p) {
            r = xsNext(r);
            pattern[p] = (int) Long.remainderUnsigned(r, 4);
        }

        int[] plants = {1000, 100000, 250000, 499000};
        for (int plant = 0; plant < plants.length; ++plant) {
            int pos = plants[plant];
            for (int k = 0; k < PATLEN; ++k) {
                text[pos + k] = pattern[k];
            }
        }

        int[] pi = new int[PATLEN];
        int pk = 0;
        for (int i = 1; i < PATLEN; ++i) {
            while (pk > 0 && pattern[pk] != pattern[i]) {
                pk = pi[pk - 1];
            }
            if (pattern[pk] == pattern[i]) ++pk;
            pi[i] = pk;
        }

        int total = 0;
        for (int f = 0; f < PATLEN; ++f) {
            total = (total * 31 + pi[f]) % MOD;
        }

        int count = 0;
        int j = 0;
        for (int i = 0; i < LEN; ++i) {
            while (j > 0 && text[i] != pattern[j]) {
                j = pi[j - 1];
            }
            if (text[i] == pattern[j]) ++j;
            if (j == PATLEN) {
                ++count;
                total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD;
                j = pi[j - 1];
            }
        }
        total = (total * 31 + count) % MOD;

        System.out.println(count);
        System.out.println(total);
    }
}
