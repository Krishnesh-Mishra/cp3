public class Main {
    static final int LEN = 200_000;
    static final int PASSES = 4;
    static final int MOD = 65_521;

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static long[] generate() {
        long[] codes = new long[LEN];
        long r = 777777;
        for (int i = 0; i < LEN; ++i) {
            r = xsNext(r);
            codes[i] = Long.remainderUnsigned(r, 256);
        }
        return codes;
    }

    static long upper(long c) {
        if (c >= 97 && c <= 122) {
            return c - 32;
        } else if (c >= 224 && c <= 254 && c != 247) {
            return c - 32;
        } else if (c == 255) {
            return 255;
        } else {
            return c;
        }
    }

    static long foldPass(long[] codes, long total0) {
        long total = total0;
        long changed = 0;
        for (int i = 0; i < LEN; ++i) {
            long c = codes[i];
            long up = upper(c);
            if (up != c) {
                changed += 1;
            }
            total = (total * 31 + up) % MOD;
        }
        total = (total * 31 + changed) % MOD;
        return total;
    }

    public static void main(String[] args) {
        long[] codes = generate();
        long total = 0;
        for (int pass = 0; pass < PASSES; ++pass) {
            total = foldPass(codes, total);
        }
        System.out.println(LEN);
        System.out.println(total);
    }
}
