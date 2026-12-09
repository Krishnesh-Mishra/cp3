import java.util.ArrayList;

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
        // Generate LEN codes 0..7 from the xorshift64 stream seeded
        // with 2718: the base code is next % 4 (a, c, g, t), and every
        // 1000th position draws again and overrides with
        // 4 + (next % 4) (b, d, h, v). The stream is an unsigned
        // 64-bit value held in a long, hence the unsigned remainder;
        // the bit pattern and values are the same as in the other
        // entries.
        long[] codes = new long[LEN];
        long state = 2718;
        for (int pos = 0; pos < LEN; ++pos) {
            state = xsNext(state);
            long code = Long.remainderUnsigned(state, 4);
            if (pos % 1000 == 999) {
                state = xsNext(state);
                code = 4 + Long.remainderUnsigned(state, 4);
            }
            codes[pos] = code;
        }

        long total = 0;

        // Phase 1: count each code 0..7 over the text and fold the
        // counts.
        long[] counts = new long[8];
        for (int i = 0; i < LEN; ++i) {
            long code = codes[i];
            counts[(int) code] = counts[(int) code] + 1;
        }
        for (int c = 0; c < 8; ++c) {
            total = (total * 31 + (counts[c] % MOD)) % MOD;
        }

        // Phase 2: hand-filter, keeping only codes 0..3 and dropping
        // 4..7; fold each kept code in order, then the drop count.
        ArrayList<Long> filtered = new ArrayList<>();
        long replacements = 0;
        for (int j = 0; j < LEN; ++j) {
            long code = codes[j];
            if (code >= 0 && code <= 3) {
                filtered.add(code);
            } else {
                replacements = replacements + 1;
            }
        }
        for (int k = 0; k < filtered.size(); ++k) {
            total = (total * 31 + filtered.get(k)) % MOD;
        }
        total = (total * 31 + replacements) % MOD;

        // Phase 3: recount codes 0..3 over the filtered array and
        // fold.
        long[] recount = new long[4];
        for (int m = 0; m < filtered.size(); ++m) {
            long code = filtered.get(m);
            recount[(int) code] = recount[(int) code] + 1;
        }
        for (int r = 0; r < 4; ++r) {
            total = (total * 31 + (recount[r] % MOD)) % MOD;
        }

        System.out.println(LEN);
        System.out.println(total);
    }
}
