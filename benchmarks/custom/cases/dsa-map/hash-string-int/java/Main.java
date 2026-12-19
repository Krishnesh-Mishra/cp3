// hash-string-int (java entry) -- one hand-written open-addressing table
// (parallel arrays, linear probing) exercised with integer keys, then reset
// and exercised with string keys. No standard-library hash table is used. Java long
// overflow wraps modulo 2^64, which is exactly the unsigned arithmetic the
// hash functions specify; >>> is the logical shift.
//
// Build:  javac -d . Main.java
// Run:    java Main
//
// Expected output: 181169 then 34992.

public class Main {
    static final int CAP = 524288;
    static final int INT_OPS = 200000;
    static final int STR_OPS = 100000;
    static final int MOD = 65521;

    static byte[] usedArr = new byte[CAP];
    static int[] keyIntArr = new int[CAP];
    static long[] keyHashArr = new long[CAP];
    static int[] valArr = new int[CAP];
    static String[] strArr = new String[CAP];

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static long hashInt(long key) {
        long z = key + 0x9E3779B97F4A7C15L;
        z = (z ^ (z >>> 30)) * 0xBF58476D1CE4E5B9L;
        z = (z ^ (z >>> 27)) * 0x94D049BB133111EBL;
        return z ^ (z >>> 31);
    }

    static long hashString(String s) {
        long h = 0xcbf29ce484222325L;
        for (int i = 0; i < s.length(); i++) {
            long c = s.charAt(i) - 'a';
            h = (h ^ c) * 1099511628211L;
        }
        return h;
    }

    static int putInt(int key, int value) {
        long h = hashInt(key);
        int idx = (int) (h & 524287L);
        while (usedArr[idx] != 0) {
            if (keyHashArr[idx] == h && keyIntArr[idx] == key) {
                valArr[idx] = value;
                return 0;
            }
            idx = (idx + 1) & (CAP - 1);
        }
        usedArr[idx] = 1;
        keyIntArr[idx] = key;
        keyHashArr[idx] = h;
        valArr[idx] = value;
        return 1;
    }

    static int getInt(int key) {
        long h = hashInt(key);
        int idx = (int) (h & 524287L);
        while (usedArr[idx] != 0) {
            if (keyHashArr[idx] == h && keyIntArr[idx] == key) {
                return valArr[idx];
            }
            idx = (idx + 1) & (CAP - 1);
        }
        return -1;
    }

    static int putString(String s, int value) {
        long h = hashString(s);
        int idx = (int) (h & 524287L);
        while (usedArr[idx] != 0) {
            if (keyHashArr[idx] == h && strArr[idx].equals(s)) {
                valArr[idx] = value;
                return 0;
            }
            idx = (idx + 1) & (CAP - 1);
        }
        usedArr[idx] = 1;
        keyHashArr[idx] = h;
        strArr[idx] = s;
        valArr[idx] = value;
        return 1;
    }

    static int getString(String s) {
        long h = hashString(s);
        int idx = (int) (h & 524287L);
        while (usedArr[idx] != 0) {
            if (keyHashArr[idx] == h && strArr[idx].equals(s)) {
                return valArr[idx];
            }
            idx = (idx + 1) & (CAP - 1);
        }
        return -1;
    }

    public static void main(String[] args) {
        long r = 12345L;
        int distinctInt = 0;
        int total = 0;
        for (int i = 0; i < INT_OPS; i++) {
            r = xsNext(r);
            int key = (int) Long.remainderUnsigned(r, 1000000L);
            distinctInt += putInt(key, key * 3 + 1);
        }
        r = 12345L;
        for (int i = 0; i < INT_OPS; i++) {
            r = xsNext(r);
            int key = (int) Long.remainderUnsigned(r, 1000000L);
            int found = getInt(key);
            int fv = found < 0 ? 0 : found;
            total = (total * 31 + (fv % MOD)) % MOD;
        }
        total = (total * 31 + distinctInt) % MOD;

        for (int i = 0; i < CAP; i++) {
            usedArr[i] = 0;
        }
        int distinctString = 0;
        r = 12345L;
        for (int i = 0; i < STR_OPS; i++) {
            StringBuilder sb = new StringBuilder(8);
            int first = 0;
            int last = 0;
            for (int j = 0; j < 8; j++) {
                r = xsNext(r);
                int c = (int) Long.remainderUnsigned(r, 26L);
                if (j == 0) first = c;
                if (j == 7) last = c;
                sb.append((char) ('a' + c));
            }
            distinctString += putString(sb.toString(), first * 100 + last);
        }
        r = 12345L;
        for (int i = 0; i < STR_OPS; i++) {
            StringBuilder sb = new StringBuilder(8);
            for (int j = 0; j < 8; j++) {
                r = xsNext(r);
                int c = (int) Long.remainderUnsigned(r, 26L);
                sb.append((char) ('a' + c));
            }
            int found = getString(sb.toString());
            int fv = found < 0 ? 0 : found;
            total = (total * 31 + (fv % MOD)) % MOD;
        }
        total = (total * 31 + distinctString) % MOD;

        System.out.println(distinctInt);
        System.out.println(total);
    }
}
