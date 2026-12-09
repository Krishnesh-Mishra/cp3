public class Main {
    static final int INT_N = 1_000_000;
    static final int STRING_N = 100_000;
    static final int OBJECT_N = 200_000;
    static final int STRING_LEN = 8;
    static final int MOD = 65521;

    static class Item {
        long key;
        long tag;

        Item(long key, long tag) {
            this.key = key;
            this.tag = tag;
        }
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static int compareStr(String a, String b) {
        int n = a.length();
        if (b.length() < n) n = b.length();
        for (int i = 0; i < n; ++i) {
            char ca = a.charAt(i);
            char cb = b.charAt(i);
            if (ca != cb) return ca < cb ? -1 : 1;
        }
        if (a.length() < b.length()) return -1;
        if (a.length() > b.length()) return 1;
        return 0;
    }

    static void sortInts(int[] a, int[] aux) {
        int n = a.length;
        int width = 1;
        while (width < n) {
            for (int lo = 0; lo < n; lo += 2 * width) {
                int mid = lo + width;
                if (mid > n) mid = n;
                int hi = lo + 2 * width;
                if (hi > n) hi = n;
                if (mid < hi) {
                    int i = lo;
                    int j = mid;
                    int k = lo;
                    while (i < mid && j < hi) {
                        if (a[i] <= a[j]) {
                            aux[k] = a[i];
                            ++i;
                        } else {
                            aux[k] = a[j];
                            ++j;
                        }
                        ++k;
                    }
                    while (i < mid) {
                        aux[k] = a[i];
                        ++i;
                        ++k;
                    }
                    while (j < hi) {
                        aux[k] = a[j];
                        ++j;
                        ++k;
                    }
                    for (int p = lo; p < hi; ++p) a[p] = aux[p];
                }
            }
            width *= 2;
        }
    }

    static void sortStrings(String[] a, String[] aux) {
        int n = a.length;
        int width = 1;
        while (width < n) {
            for (int lo = 0; lo < n; lo += 2 * width) {
                int mid = lo + width;
                if (mid > n) mid = n;
                int hi = lo + 2 * width;
                if (hi > n) hi = n;
                if (mid < hi) {
                    int i = lo;
                    int j = mid;
                    int k = lo;
                    while (i < mid && j < hi) {
                        if (compareStr(a[i], a[j]) <= 0) {
                            aux[k] = a[i];
                            ++i;
                        } else {
                            aux[k] = a[j];
                            ++j;
                        }
                        ++k;
                    }
                    while (i < mid) {
                        aux[k] = a[i];
                        ++i;
                        ++k;
                    }
                    while (j < hi) {
                        aux[k] = a[j];
                        ++j;
                        ++k;
                    }
                    for (int p = lo; p < hi; ++p) a[p] = aux[p];
                }
            }
            width *= 2;
        }
    }

    static void sortItems(Item[] a, Item[] aux) {
        int n = a.length;
        int width = 1;
        while (width < n) {
            for (int lo = 0; lo < n; lo += 2 * width) {
                int mid = lo + width;
                if (mid > n) mid = n;
                int hi = lo + 2 * width;
                if (hi > n) hi = n;
                if (mid < hi) {
                    int i = lo;
                    int j = mid;
                    int k = lo;
                    while (i < mid && j < hi) {
                        if (a[i].key <= a[j].key) {
                            aux[k] = a[i];
                            ++i;
                        } else {
                            aux[k] = a[j];
                            ++j;
                        }
                        ++k;
                    }
                    while (i < mid) {
                        aux[k] = a[i];
                        ++i;
                        ++k;
                    }
                    while (j < hi) {
                        aux[k] = a[j];
                        ++j;
                        ++k;
                    }
                    for (int p = lo; p < hi; ++p) a[p] = aux[p];
                }
            }
            width *= 2;
        }
    }

    public static void main(String[] args) {
        long r = 12345;
        long total = 0;

        int[] ints = new int[INT_N];
        for (int i = 0; i < INT_N; ++i) {
            r = xsNext(r);
            ints[i] = (int) Long.remainderUnsigned(r, 1_000_000);
        }
        sortInts(ints, new int[INT_N]);
        for (int v : ints) total = (total * 31 + (v % MOD)) % MOD;

        String[] strings = new String[STRING_N];
        for (int i = 0; i < STRING_N; ++i) {
            StringBuilder s = new StringBuilder(STRING_LEN);
            for (int j = 0; j < STRING_LEN; ++j) {
                r = xsNext(r);
                s.append((char) ('a' + Long.remainderUnsigned(r, 26)));
            }
            strings[i] = s.toString();
        }
        sortStrings(strings, new String[STRING_N]);
        for (String s : strings) {
            for (int j = 0; j < s.length(); ++j) {
                total = (total * 31 + s.charAt(j)) % MOD;
            }
        }

        Item[] items = new Item[OBJECT_N];
        for (int i = 0; i < OBJECT_N; ++i) {
            r = xsNext(r);
            items[i] = new Item(Long.remainderUnsigned(r, 100_000), i);
        }
        sortItems(items, new Item[OBJECT_N]);
        for (Item item : items) total = (total * 31 + (item.tag % MOD)) % MOD;

        System.out.println(INT_N);
        System.out.println(total);
    }
}
