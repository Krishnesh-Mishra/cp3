// k-nucleotide (java entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written array indexed
// by the base-4 code of each k-mer; no standard-library hash table is
// used. Java long overflow wraps modulo 2^64, which is exactly the
// unsigned arithmetic the stream specifies; >>> is the logical shift.
//
// Build:  javac -d . Main.java
// Run:    java Main
//
// Expected output: 200000 then 32755.

public class Main {
    static final int LEN = 200000;
    static final int MOD = 65521;

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    public static void main(String[] args) {
        long r = 99991L;
        long[] seq = new long[LEN];
        for (int i = 0; i < LEN; i++) {
            r = xsNext(r);
            seq[i] = Long.remainderUnsigned(r, 4L);
        }

        long total = 0;
        for (long k = 1; k <= 4; k++) {
            long size = 1;
            for (long t0 = 0; t0 < k; t0++) {
                size = size * 4;
            }
            long[] counts = new long[(int) size];
            for (long pos = 0; pos <= LEN - k; pos++) {
                long idx = 0;
                for (long t = 0; t < k; t++) {
                    idx = idx * 4 + seq[(int) (pos + t)];
                }
                counts[(int) idx] += 1;
            }
            long maxIdx = 0;
            long maxCount = 0;
            for (long sIdx = 0; sIdx < size; sIdx++) {
                if (counts[(int) sIdx] > maxCount) {
                    maxCount = counts[(int) sIdx];
                    maxIdx = sIdx;
                }
            }
            for (long f = 0; f < size; f++) {
                total = (total * 31 + (counts[(int) f] % MOD)) % MOD;
            }
            total = (total * 31 + maxIdx) % MOD;
            total = (total * 31 + (maxCount % MOD)) % MOD;
        }

        System.out.println(LEN);
        System.out.println(total);
    }
}
