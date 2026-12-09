public class Main {
    static final int COUNT = 200_000;
    static final int MOD = 65521;

    // The u64 state lives in a signed long (same bits); >>> is the
    // logical shift and remainderUnsigned below reads the draws unsigned.
    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static int norm(int v) {
        return ((v % MOD) + MOD) % MOD;
    }

    // Hand-written parse of the integer part only: optional '-' (45), then
    // digits (48..57) until '.' (46). No library conversion is used.
    static int parseIntHand(int[] codes) {
        int idx = 0;
        int sign = 1;
        if (codes[idx] == 45) {
            sign = -1;
            idx++;
        }
        int v = 0;
        while (idx < codes.length && codes[idx] != 46) {
            v = v * 10 + (codes[idx] - 48);
            idx++;
        }
        return sign * v;
    }

    // Hand-written parse in integer thousandths:
    // sign * (intPart * 1000 + frac), where the exactly three fractional
    // digits form frac (e.g. 007 -> 7).
    static int parseThousandthsHand(int[] codes) {
        int idx = 0;
        int sign = 1;
        if (codes[idx] == 45) {
            sign = -1;
            idx++;
        }
        int intPart = 0;
        while (idx < codes.length && codes[idx] != 46) {
            intPart = intPart * 10 + (codes[idx] - 48);
            idx++;
        }
        idx++; // skip '.'
        int frac = 0;
        while (idx < codes.length) {
            frac = frac * 10 + (codes[idx] - 48);
            idx++;
        }
        return sign * (intPart * 1000 + frac);
    }

    // Hand-written format of a thousandths value back to codes by divmod:
    // optional '-', integer digits via a reversed buffer, '.', then three
    // zero-padded fractional digits. Writes into buf, returns its length.
    static int formatBack(int v, int[] buf) {
        int len = 0;
        boolean neg = v < 0;
        int mag = v;
        if (neg) mag = -v;
        if (neg) {
            buf[len] = 45;
            len++;
        }
        int intPart = mag / 1000;
        int fracPart = mag % 1000;
        if (intPart == 0) {
            buf[len] = 48;
            len++;
        } else {
            int[] rev = new int[8];
            int revLen = 0;
            int t = intPart;
            while (t > 0) {
                rev[revLen] = 48 + (t % 10);
                revLen++;
                t = t / 10;
            }
            for (int k = revLen - 1; k >= 0; k--) {
                buf[len] = rev[k];
                len++;
            }
        }
        buf[len] = 46;
        len++;
        buf[len] = 48 + fracPart / 100;
        len++;
        buf[len] = 48 + (fracPart / 10) % 10;
        len++;
        buf[len] = 48 + fracPart % 10;
        len++;
        return len;
    }

    public static void main(String[] args) {
        int[][] entries = new int[COUNT][];
        long r = 1357L;
        for (int i = 0; i < COUNT; ++i) {
            r = xsNext(r);
            boolean neg = Long.remainderUnsigned(r, 4) == 0;
            r = xsNext(r);
            int intPart = (int) Long.remainderUnsigned(r, 100000);
            r = xsNext(r);
            int fracPart = (int) Long.remainderUnsigned(r, 1000);
            int[] tmp = new int[10];
            int len = 0;
            if (neg) {
                tmp[len] = 45;
                len++;
            }
            if (intPart == 0) {
                tmp[len] = 48;
                len++;
            } else {
                int[] rev = new int[8];
                int revLen = 0;
                int t = intPart;
                while (t > 0) {
                    rev[revLen] = 48 + (t % 10);
                    revLen++;
                    t = t / 10;
                }
                for (int k = revLen - 1; k >= 0; k--) {
                    tmp[len] = rev[k];
                    len++;
                }
            }
            tmp[len] = 46;
            len++;
            tmp[len] = 48 + fracPart / 100;
            len++;
            tmp[len] = 48 + (fracPart / 10) % 10;
            len++;
            tmp[len] = 48 + fracPart % 10;
            len++;
            int[] codes = new int[len];
            for (int k = 0; k < len; ++k) {
                codes[k] = tmp[k];
            }
            entries[i] = codes;
        }

        int total = 0;
        int[] fmtBuf = new int[16];
        for (int i = 0; i < COUNT; ++i) {
            int[] codes = entries[i];
            int vi = parseIntHand(codes);
            total = (total * 31 + norm(vi)) % MOD;
            int vt = parseThousandthsHand(codes);
            total = (total * 31 + norm(vt)) % MOD;
            int flen = formatBack(vt, fmtBuf);
            for (int k = 0; k < flen; ++k) {
                total = (total * 31 + fmtBuf[k]) % MOD;
            }
        }
        System.out.println(COUNT);
        System.out.println(total);
    }
}
