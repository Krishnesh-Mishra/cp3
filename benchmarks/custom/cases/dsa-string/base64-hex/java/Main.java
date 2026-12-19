// base64-hex (java entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere.
//
// Build:  javac -d . Main.java
// Run:    java Main

public class Main {
    static final int LEN = 300003;
    static final long MOD = 65521;
    static final String ALPHABET =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    public static void main(String[] args) {
        long[] bytes = new long[LEN];
        long state = 11223;
        for (int i = 0; i < LEN; ++i) {
            state = xsNext(state);
            bytes[i] = Long.remainderUnsigned(state, 256);
        }

        long total = 0;

        // Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
        // table[d]. Fold each digit value (hi, then lo) itself, 0..15.
        for (int i = 0; i < LEN; ++i) {
            long b = bytes[i];
            long hi = b / 16;
            long lo = b % 16;
            total = (total * 31 + hi) % MOD;
            total = (total * 31 + lo) % MOD;
        }

        // Phase 2: base64 encode triples. Fold each alphabet code
        // (ASCII) in order; LEN is divisible by 3, so there are no
        // '=' pads here.
        for (int i = 0; i < LEN; i += 3) {
            long b0 = bytes[i];
            long b1 = bytes[i + 1];
            long b2 = bytes[i + 2];
            long n = (b0 << 16) | (b1 << 8) | b2;
            long idx0 = (n >> 18) & 63;
            long idx1 = (n >> 12) & 63;
            long idx2 = (n >> 6) & 63;
            long idx3 = n & 63;
            total = (total * 31 + ALPHABET.charAt((int) idx0)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) idx1)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) idx2)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) idx3)) % MOD;
        }

        // Phase 3: tail padding. Missing bytes are zero for the index
        // computation; pad positions fold '=' (61) instead of a code.
        {
            long n1 = 200L << 16;
            long t0 = (n1 >> 18) & 63;
            long t1 = (n1 >> 12) & 63;
            total = (total * 31 + ALPHABET.charAt((int) t0)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) t1)) % MOD;
            total = (total * 31 + 61) % MOD;
            total = (total * 31 + 61) % MOD;
        }
        {
            long n2 = (200L << 16) | (201L << 8);
            long t0 = (n2 >> 18) & 63;
            long t1 = (n2 >> 12) & 63;
            long t2 = (n2 >> 6) & 63;
            total = (total * 31 + ALPHABET.charAt((int) t0)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) t1)) % MOD;
            total = (total * 31 + ALPHABET.charAt((int) t2)) % MOD;
            total = (total * 31 + 61) % MOD;
        }

        // Phase 4: hand-decode. Regenerate the Phase 2 indices from
        // the bytes identically, decode each triple back to bytes,
        // fold them.
        for (int i = 0; i < LEN; i += 3) {
            long b0 = bytes[i];
            long b1 = bytes[i + 1];
            long b2 = bytes[i + 2];
            long n = (b0 << 16) | (b1 << 8) | b2;
            long idx0 = (n >> 18) & 63;
            long idx1 = (n >> 12) & 63;
            long idx2 = (n >> 6) & 63;
            long idx3 = n & 63;
            long d0 = (idx0 << 2) | (idx1 >> 4);
            long d1 = ((idx1 & 15) << 4) | (idx2 >> 2);
            long d2 = ((idx2 & 3) << 6) | idx3;
            total = (total * 31 + d0) % MOD;
            total = (total * 31 + d1) % MOD;
            total = (total * 31 + d2) % MOD;
        }

        System.out.println(LEN);
        System.out.println(total);
    }
}
