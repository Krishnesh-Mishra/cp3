public class Main {
    static final int LEN = 200_000;
    static final long MOD = 65521;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    public static void main(String[] args) {
        long state = 31337;
        long[] seq = new long[LEN];
        for (int i = 0; i < LEN; ++i) {
            state = xsNext(state);
            seq[i] = Long.remainderUnsigned(state, 4);
        }

        long[] counts = new long[4];
        long total = 0;
        for (int pos = LEN - 1; pos >= 0; --pos) {
            long c = 3 - seq[pos];
            total = (total * 31 + c) % MOD;
            counts[(int) c]++;
        }
        for (int i = 0; i < 4; ++i) {
            total = (total * 31 + (counts[i] % MOD)) % MOD;
        }

        System.out.println(LEN);
        System.out.println(total);
    }
}
