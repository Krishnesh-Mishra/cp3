public class Main {
    static final long LEN = 1_000_000;
    static final long MOD = 65521;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    static class CharIter {
        long[] arr;
        long index;

        CharIter(long[] arr, long index) {
            this.arr = arr;
            this.index = index;
        }

        boolean hasNext() {
            return index < arr.length;
        }

        long next() {
            long v = arr[(int) index];
            index += 1;
            return v;
        }
    }

    public static void main(String[] args) {
        long r = 97531;
        long[] codes = new long[(int) LEN];
        for (long i = 0; i < LEN; ++i) {
            r = xsNext(r);
            codes[(int) i] = 97 + Long.remainderUnsigned(r, 26);
        }

        long total = 0;
        long vowels = 0;

        // Style 1: index loop.
        for (long i = 0; i < LEN; ++i) {
            long code = codes[(int) i];
            total = (total * 31 + code) % MOD;
            if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
                vowels += 1;
            }
        }
        total = (total * 31 + vowels) % MOD;

        // Style 2: iterator object.
        vowels = 0;
        CharIter charIter = new CharIter(codes, 0);
        while (charIter.hasNext()) {
            long code = charIter.next();
            total = (total * 31 + code) % MOD;
            if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
                vowels += 1;
            }
        }
        total = (total * 31 + vowels) % MOD;

        // Style 3: reverse index loop.
        vowels = 0;
        for (long i = LEN - 1; i >= 0; --i) {
            long code = codes[(int) i];
            total = (total * 31 + code) % MOD;
            if (code == 97 || code == 101 || code == 105 || code == 111 || code == 117) {
                vowels += 1;
            }
        }
        total = (total * 31 + vowels) % MOD;

        System.out.println(LEN);
        System.out.println(total);
    }
}
