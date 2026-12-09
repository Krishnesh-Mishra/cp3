import java.util.ArrayList;

// string-builder -- hand-written Builder over a growable code array:
// appends 100000 pieces of 6 codes each (a letter code and five digit
// codes from an xorshift64 stream seeded with 2468), folding a
// snapshot every 10000 pieces and the full buffer at the end, then
// rebuilds the first 1000 pieces by hand copying into a fresh array
// each step (quadratic concat) and folds that too. Codes are stored
// as ints; no string type is involved.

public class Main {
    static final long SEED = 2468;
    static final long PIECES = 100000;
    static final long SNAP_EVERY = 10000;
    static final long CONCAT_PIECES = 1000;
    static final long MOD = 65521;

    static class Builder {
        ArrayList<Integer> buf = new ArrayList<>();

        void appendCode(int code) {
            buf.add(code);
        }

        void appendPiece(ArrayList<Integer> piece) {
            for (int code : piece) {
                appendCode(code);
            }
        }

        ArrayList<Integer> toCodes() {
            return buf;
        }
    }

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    // Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
    static long foldRange(ArrayList<Integer> codes, long lo, long hi) {
        long hash = 0;
        for (long i = lo; i < hi; ++i) {
            hash = (hash * 31 + codes.get((int) i)) % MOD;
        }
        return hash;
    }

    public static void main(String[] args) {
        // The stream is an unsigned 64-bit value held in a long, hence
        // the unsigned remainder for the modulo operations.
        long total = 0;
        long state = SEED;
        Builder b = new Builder();
        for (long p = 0; p < PIECES; ++p) {
            ArrayList<Integer> piece = new ArrayList<>();
            state = xsNext(state);
            piece.add(97 + (int) Long.remainderUnsigned(state, 26));
            for (int k = 0; k < 5; ++k) {
                state = xsNext(state);
                piece.add(48 + (int) Long.remainderUnsigned(state, 10));
            }
            b.appendPiece(piece);
            if ((p + 1) % SNAP_EVERY == 0) {
                ArrayList<Integer> snapshot = b.toCodes();
                long snapLen = snapshot.size();
                total = (total * 31 + (snapLen % MOD)) % MOD;
                total = (total * 31 + foldRange(snapshot, snapLen - 16, snapLen)) % MOD;
            }
        }

        long finalLen = b.toCodes().size();
        total = (total * 31 + (finalLen % MOD)) % MOD;
        total = (total * 31 + foldRange(b.toCodes(), 0, finalLen)) % MOD;

        // Concat phase: regenerate the same stream from the seed and
        // rebuild its first CONCAT_PIECES pieces by hand-copying into
        // a fresh array each step.
        state = SEED;
        ArrayList<Integer> s = new ArrayList<>();
        for (long q = 0; q < CONCAT_PIECES; ++q) {
            ArrayList<Integer> piece = new ArrayList<>();
            state = xsNext(state);
            piece.add(97 + (int) Long.remainderUnsigned(state, 26));
            for (int k = 0; k < 5; ++k) {
                state = xsNext(state);
                piece.add(48 + (int) Long.remainderUnsigned(state, 10));
            }
            ArrayList<Integer> t = new ArrayList<>();
            for (int code : s) {
                t.add(code);
            }
            for (int code : piece) {
                t.add(code);
            }
            s = t;
        }

        long concatLen = s.size();
        total = (total * 31 + (concatLen % MOD)) % MOD;
        total = (total * 31 + foldRange(s, 0, concatLen)) % MOD;

        System.out.println(finalLen);
        System.out.println(total);
    }
}
