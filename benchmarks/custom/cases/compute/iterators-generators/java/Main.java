// iterators-generators (java entry) -- three hand-written iterator objects
// consumed by explicit while (hasNext()) loops: an array iterator, a
// Fibonacci generator-style iterator, and a range iterator. Same workload,
// protocol and output as every other entry (expected lines in the README).

public class Main {
    private static final long N = 500_000;
    private static final long FIB_COUNT = 100_000;
    private static final long RANGE_STEP = 7;
    private static final long RANGE_END = 1_000_000;
    private static final long MOD = 65521;
    private static final long FIB_MOD = 1000003;

    static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    static class ArrayIter {
        long[] arr;
        long index;
        long limit;

        ArrayIter(long[] arr, long index, long limit) {
            this.arr = arr;
            this.index = index;
            this.limit = limit;
        }

        boolean hasNext() {
            return index < limit;
        }

        long next() {
            long v = arr[(int) index];
            index += 1;
            return v;
        }
    }

    static class FibIter {
        long a;
        long b;
        long left;

        FibIter(long a, long b, long left) {
            this.a = a;
            this.b = b;
            this.left = left;
        }

        boolean hasNext() {
            return left > 0;
        }

        long next() {
            long v = a;
            long na = b;
            long nb = (a + b) % FIB_MOD;
            a = na;
            b = nb;
            left -= 1;
            return v;
        }
    }

    static class RangeIter {
        long cur;
        long step;
        long end;

        RangeIter(long cur, long step, long end) {
            this.cur = cur;
            this.step = step;
            this.end = end;
        }

        boolean hasNext() {
            return cur < end;
        }

        long next() {
            long v = cur;
            cur += step;
            return v;
        }
    }

    public static void main(String[] args) {
        long r = 12345;
        long[] arr = new long[(int) N];
        for (long i = 0; i < N; ++i) {
            r = xsNext(r);
            arr[(int) i] = Long.remainderUnsigned(r, 100000);
        }

        long consumed = 0;
        long total = 0;

        ArrayIter arrayIter = new ArrayIter(arr, 0, N);
        while (arrayIter.hasNext()) {
            long v = arrayIter.next();
            consumed += 1;
            total = (total * 31 + (v % MOD)) % MOD;
        }

        FibIter fibIter = new FibIter(0, 1, FIB_COUNT);
        while (fibIter.hasNext()) {
            long v = fibIter.next();
            consumed += 1;
            total = (total * 31 + (v % MOD)) % MOD;
        }

        RangeIter rangeIter = new RangeIter(0, RANGE_STEP, RANGE_END);
        while (rangeIter.hasNext()) {
            long v = rangeIter.next();
            consumed += 1;
            total = (total * 31 + (v % MOD)) % MOD;
        }

        System.out.println(consumed);
        System.out.println(total);
    }
}
