// template-format (java entry) -- hand-written template formatter over
// integer codes: records from xorshift64 seeded with 13579 are substituted
// into the template code array by scanning for '{' (123) ... '}' (125),
// hand-comparing the placeholder name codes to the known key code arrays,
// and appending hand-formatted value codes to an output code array. No
// library string substitution/format function is used anywhere.
//
// Build:  javac -d . Main.java
// Run:    java Main

public class Main {
    static final int RECORDS = 20000;
    static final int MOD = 65521;

    // Template codes for:
    // user={name} score={score} ratio={ratio} ok={ok} items={items}
    static final int[] TEMPLATE = {
        117, 115, 101, 114, 61, 123, 110, 97, 109, 101, 125, 32,
        115, 99, 111, 114, 101, 61, 123, 115, 99, 111, 114, 101, 125, 32,
        114, 97, 116, 105, 111, 61, 123, 114, 97, 116, 105, 111, 125, 32,
        111, 107, 61, 123, 111, 107, 125, 32,
        105, 116, 101, 109, 115, 61, 123, 105, 116, 101, 109, 115, 125,
    };
    static final int[] KEY_NAME = {110, 97, 109, 101};
    static final int[] KEY_SCORE = {115, 99, 111, 114, 101};
    static final int[] KEY_RATIO = {114, 97, 116, 105, 111};
    static final int[] KEY_OK = {111, 107};
    static final int[] KEY_ITEMS = {105, 116, 101, 109, 115};

    // The u64 state lives in a signed long (same bits); >>> is the
    // logical shift and remainderUnsigned below reads the draws unsigned.
    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    // Hand-written decimal formatting by divmod: digits via a reversed
    // buffer, no leading zeros except 0 itself. Writes into out at
    // outLen, returns the new length.
    static int appendDecimal(int[] out, int outLen, int value) {
        if (value == 0) {
            out[outLen] = 48;
            return outLen + 1;
        }
        int[] rev = new int[8];
        int revLen = 0;
        int t = value;
        while (t > 0) {
            rev[revLen] = 48 + (t % 10);
            revLen++;
            t /= 10;
        }
        for (int k = revLen - 1; k >= 0; k--) {
            out[outLen] = rev[k];
            outLen++;
        }
        return outLen;
    }

    // Hand comparison of aLen codes in a against bLen codes in b.
    static boolean equalCodes(int[] a, int aLen, int[] b, int bLen) {
        if (aLen != bLen) {
            return false;
        }
        int i = 0;
        while (i < aLen) {
            if (a[i] != b[i]) {
                return false;
            }
            i++;
        }
        return true;
    }

    public static void main(String[] args) {
        long state = 13579L;
        int total = 0;
        int[] out = new int[128];
        for (int rec = 0; rec < RECORDS; ++rec) {
            int[] nameCodes = new int[5];
            for (int j = 0; j < 5; ++j) {
                state = xsNext(state);
                nameCodes[j] = 97 + (int) Long.remainderUnsigned(state, 26);
            }
            state = xsNext(state);
            int score = (int) Long.remainderUnsigned(state, 100000);
            state = xsNext(state);
            int ratioThousandths = (int) Long.remainderUnsigned(state, 100000);
            state = xsNext(state);
            boolean ok = Long.remainderUnsigned(state, 2) == 0;
            int[] items = new int[3];
            for (int j = 0; j < 3; ++j) {
                state = xsNext(state);
                items[j] = (int) Long.remainderUnsigned(state, 1000);
            }

            int outLen = 0;
            int templateLen = TEMPLATE.length;
            int ti = 0;
            while (ti < templateLen) {
                int code = TEMPLATE[ti];
                if (code != 123) {
                    out[outLen] = code;
                    outLen++;
                    ti++;
                } else {
                    ti++; // skip '{'
                    int[] ph = new int[8];
                    int phLen = 0;
                    while (ti < templateLen && TEMPLATE[ti] != 125) {
                        ph[phLen] = TEMPLATE[ti];
                        phLen++;
                        ti++;
                    }
                    ti++; // skip '}'
                    if (equalCodes(ph, phLen, KEY_NAME, 4)) {
                        int j = 0;
                        while (j < 5) {
                            out[outLen] = nameCodes[j];
                            outLen++;
                            j++;
                        }
                    } else if (equalCodes(ph, phLen, KEY_SCORE, 5)) {
                        outLen = appendDecimal(out, outLen, score);
                    } else if (equalCodes(ph, phLen, KEY_RATIO, 5)) {
                        int intPart = ratioThousandths / 1000;
                        int frac = ratioThousandths % 1000;
                        outLen = appendDecimal(out, outLen, intPart);
                        out[outLen] = 46;
                        outLen++;
                        out[outLen] = 48 + frac / 100;
                        outLen++;
                        out[outLen] = 48 + (frac / 10) % 10;
                        outLen++;
                        out[outLen] = 48 + frac % 10;
                        outLen++;
                    } else if (equalCodes(ph, phLen, KEY_OK, 2)) {
                        if (ok) {
                            out[outLen] = 116;
                            outLen++;
                            out[outLen] = 114;
                            outLen++;
                            out[outLen] = 117;
                            outLen++;
                            out[outLen] = 101;
                            outLen++;
                        } else {
                            out[outLen] = 102;
                            outLen++;
                            out[outLen] = 97;
                            outLen++;
                            out[outLen] = 108;
                            outLen++;
                            out[outLen] = 115;
                            outLen++;
                            out[outLen] = 101;
                            outLen++;
                        }
                    } else if (equalCodes(ph, phLen, KEY_ITEMS, 5)) {
                        out[outLen] = 91;
                        outLen++;
                        outLen = appendDecimal(out, outLen, items[0]);
                        out[outLen] = 44;
                        outLen++;
                        out[outLen] = 32;
                        outLen++;
                        outLen = appendDecimal(out, outLen, items[1]);
                        out[outLen] = 44;
                        outLen++;
                        out[outLen] = 32;
                        outLen++;
                        outLen = appendDecimal(out, outLen, items[2]);
                        out[outLen] = 93;
                        outLen++;
                    }
                }
            }

            total = (total * 31 + outLen) % MOD;
            int i = 0;
            while (i < outLen) {
                total = (total * 31 + out[i]) % MOD;
                i++;
            }
        }

        System.out.println(RECORDS);
        System.out.println(total);
    }
}
