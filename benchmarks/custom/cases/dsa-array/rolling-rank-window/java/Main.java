class Main {
    public static void main(String[] args) {
        int[] a = new int[4096];
        for (int i = 0; i < a.length; ++i) a[i] = i * 97 % 1009 - 504;
        long trace = 0, folded = 0;
        for (int k = 0; k < 60000; ++k) {
            int p = 1 + k * 187 % 3711, n = 3 + k * 67 % 257;
            if ((k & 1) == 0) {
                int value = a[p];
                System.arraycopy(a, p + 1, a, p, n - 1);
                a[p + n - 1] = value;
            } else {
                int value = a[p + n - 1];
                System.arraycopy(a, p, a, p + 1, n - 1);
                a[p] = value;
            }
            trace += (1L + k % 17) * a[p + k % n];
        }
        for (int i = 0; i < a.length; ++i) folded += (1L + i % 251) * a[i];
        System.out.println(trace);
        System.out.println(folded);
    }
}
