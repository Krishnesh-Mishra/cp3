public class Main {
    static final int SEG_LEN = 250_000;
    static final int MOD = 65521;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    public static void main(String[] args) {
        long state = 12345;
        int total = 0;

        // Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
        int[] one = new int[SEG_LEN];
        for (int i = 0; i < SEG_LEN; ++i) {
            state = xsNext(state);
            one[i] = (int) Long.remainderUnsigned(state, 26);
        }
        int countOne = 0;
        for (int i = 0; i < SEG_LEN; ++i) {
            total = (total * 31 + one[i]) % MOD;
            ++countOne;
        }

        // Segment THREE: 250000 residues repeating "acgtacgtac"
        // (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
        int[] pattern = {0, 2, 6, 19, 0, 2, 6, 19, 0, 2};
        int[] three = new int[SEG_LEN];
        for (int i = 0; i < SEG_LEN; ++i) {
            three[i] = pattern[i % 10];
        }
        int countThree = 0;
        for (int i = 0; i < SEG_LEN; ++i) {
            total = (total * 31 + three[i]) % MOD;
            ++countThree;
        }

        // Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
        // same stream (weights a=30, c=20, g=20, t=30).
        int[] two = new int[SEG_LEN];
        for (int i = 0; i < SEG_LEN; ++i) {
            state = xsNext(state);
            long draw = Long.remainderUnsigned(state, 100);
            int code;
            if (draw < 30) {
                code = 0;
            } else if (draw < 50) {
                code = 2;
            } else if (draw < 70) {
                code = 6;
            } else {
                code = 19;
            }
            two[i] = code;
        }
        int countTwo = 0;
        for (int i = 0; i < SEG_LEN; ++i) {
            total = (total * 31 + two[i]) % MOD;
            ++countTwo;
        }

        System.out.println(countOne + countThree + countTwo);
        System.out.println(total);
    }
}
