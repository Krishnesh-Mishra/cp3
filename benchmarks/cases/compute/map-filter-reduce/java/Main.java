public class Main {
    static final int N = 1_000_000;
    static final int PASSES = 4;
    static final int MOD = 65521;

    @FunctionalInterface
    interface MapFn {
        long apply(long x);
    }

    @FunctionalInterface
    interface FilterFn {
        boolean test(long x);
    }

    @FunctionalInterface
    interface ReduceFn {
        long apply(long acc, long x);
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static long[] mapArr(long[] arr, MapFn f) {
        long[] out = new long[arr.length];
        for (int i = 0; i < arr.length; ++i) {
            out[i] = f.apply(arr[i]);
        }
        return out;
    }

    static long[] filterArr(long[] arr, FilterFn pred) {
        long[] buffer = new long[arr.length];
        int count = 0;
        for (int i = 0; i < arr.length; ++i) {
            if (pred.test(arr[i])) {
                buffer[count] = arr[i];
                ++count;
            }
        }
        long[] out = new long[count];
        for (int i = 0; i < count; ++i) {
            out[i] = buffer[i];
        }
        return out;
    }

    static long reduceArr(long[] arr, long init, ReduceFn f) {
        long acc = init;
        for (int i = 0; i < arr.length; ++i) {
            acc = f.apply(acc, arr[i]);
        }
        return acc;
    }

    public static void main(String[] args) {
        long[] base = new long[N];
        long r = 12345;
        for (int i = 0; i < N; ++i) {
            r = xsNext(r);
            base[i] = Long.remainderUnsigned(r, 1000);
        }

        long total = 0;
        for (int pass = 0; pass < PASSES; ++pass) {
            long[] mapped = mapArr(base, x -> x * 3 + 1);
            long[] filtered = filterArr(mapped, x -> (x % 7) < 3);
            long reduced = reduceArr(filtered, 0, (acc, x) -> (acc * 31 + x) % MOD);
            total = (total * 31 + reduced) % MOD;
        }
        System.out.println(N);
        System.out.println(total);
    }
}
