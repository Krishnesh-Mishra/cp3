public class Main {
    static final int N = 200_000;
    static final int MOD = 65_521;

    @FunctionalInterface
    interface Before {
        boolean before(int a, int b);
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static int[] generate() {
        int[] arr = new int[N];
        long r = 12345;
        for (int i = 0; i < N; ++i) {
            r = xsNext(r);
            arr[i] = (int) Long.remainderUnsigned(r, 1_000_000);
        }
        return arr;
    }

    static void sortRange(int[] arr, int[] tmp, int lo, int hi, Before cmp) {
        if (hi - lo <= 1) return;
        int mid = (lo + hi) / 2;
        sortRange(arr, tmp, lo, mid, cmp);
        sortRange(arr, tmp, mid, hi, cmp);
        int i = lo;
        int j = mid;
        int k = lo;
        while (i < mid && j < hi) {
            if (cmp.before(arr[i], arr[j])) {
                tmp[k] = arr[i];
                ++i;
            } else {
                tmp[k] = arr[j];
                ++j;
            }
            ++k;
        }
        while (i < mid) {
            tmp[k] = arr[i];
            ++i;
            ++k;
        }
        while (j < hi) {
            tmp[k] = arr[j];
            ++j;
            ++k;
        }
        int p = lo;
        while (p < hi) {
            arr[p] = tmp[p];
            ++p;
        }
    }

    static void sortWithComparator(int[] arr, Before cmp) {
        int[] tmp = new int[N];
        sortRange(arr, tmp, 0, N, cmp);
    }

    static int fold(int[] arr, int total) {
        for (int i = 0; i < N; ++i) {
            total = (total * 31 + arr[i]) % MOD;
        }
        return total;
    }

    public static void main(String[] args) {
        int total = 0;
        int[] arr = generate();
        sortWithComparator(arr, (a, b) -> a < b);
        total = fold(arr, total);
        arr = generate();
        sortWithComparator(arr, (a, b) -> a > b);
        total = fold(arr, total);
        System.out.println(N);
        System.out.println(total);
    }
}
