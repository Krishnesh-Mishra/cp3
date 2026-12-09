import java.util.ArrayList;

public class Main {
    static final int WORDS = 20000;
    static final int MOD = 65521;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    // Uniform representation: the text is an i64 code array (one code per
    // character), built word by word with a single space code 32 between
    // words. No string is ever materialised; split/join/replace/indexOf
    // below are hand-written loops over these code arrays.
    static ArrayList<Long> build() {
        long r = 12345;
        ArrayList<Long> text = new ArrayList<>();
        for (int w = 0; w < WORDS; ++w) {
            if (w > 0) text.add(32L);
            r = xsNext(r);
            long len = 3 + Long.remainderUnsigned(r, 8);
            for (long j = 0; j < len; ++j) {
                r = xsNext(r);
                text.add(97 + Long.remainderUnsigned(r, 26));
            }
        }
        return text;
    }

    public static void main(String[] args) {
        ArrayList<Long> text = build();
        long total = 0;

        // split: hand scan on space code 32; parts are the maximal runs
        // between spaces (single spaces, so no empty parts). Record each
        // part's start/length and fold len, first code, last code.
        ArrayList<Long> starts = new ArrayList<>();
        ArrayList<Long> lens = new ArrayList<>();
        int n = text.size();
        int i = 0;
        while (i < n) {
            if (text.get(i) == 32) {
                ++i;
                continue;
            }
            int start = i;
            while (i < n && text.get(i) != 32) ++i;
            long len = i - start;
            starts.add((long) start);
            lens.add(len);
            total = (total * 31 + len) % MOD;
            total = (total * 31 + text.get(start)) % MOD;
            total = (total * 31 + text.get((int) (start + len - 1))) % MOD;
        }
        int parts = starts.size();

        // join: hand copy of the parts into a new code array with '-'
        // code 45 between parts; fold the joined length, then every code.
        ArrayList<Long> joined = new ArrayList<>();
        for (int p = 0; p < parts; ++p) {
            if (p > 0) joined.add(45L);
            for (long k = 0; k < lens.get(p); ++k) {
                joined.add(text.get((int) (starts.get(p) + k)));
            }
        }
        total = (total * 31 + joined.size()) % MOD;
        for (long c : joined) {
            total = (total * 31 + c) % MOD;
        }

        // indexOf on the ORIGINAL text array: hand search for the pattern
        // codes [116, 104, 101] ("the"), counting overlapping occurrences.
        // Fold the first index (-1 folds as 0), then the count.
        long first = -1;
        long count = 0;
        i = 0;
        while (i + 3 <= n) {
            if (text.get(i) == 116 && text.get(i + 1) == 104 && text.get(i + 2) == 101) {
                if (first == -1) first = i;
                ++count;
            }
            ++i;
        }
        total = (total * 31 + (first >= 0 ? first : 0)) % MOD;
        total = (total * 31 + count) % MOD;

        // replace: hand rewrite of code 101 ('e') to 69 ('E') in the joined
        // array in place, counting replacements; fold the count, then roll
        // every code of the replaced array into the total.
        long repl = 0;
        for (int j = 0; j < joined.size(); ++j) {
            if (joined.get(j) == 101) {
                joined.set(j, 69L);
                ++repl;
            }
        }
        total = (total * 31 + repl) % MOD;
        for (long c : joined) {
            total = (total * 31 + c) % MOD;
        }

        System.out.println(parts);
        System.out.println(total);
    }
}
