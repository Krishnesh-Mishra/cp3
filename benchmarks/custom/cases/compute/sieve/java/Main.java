public class Main {
    static final int N = 5_000_000;
    static final int MOD = 65521;

    public static void main(String[] args) {
        long[] is_composite = new long[N + 1];
        is_composite[0] = 1;
        is_composite[1] = 1;
        // Odd-only marking below never touches even numbers, so every even
        // number from 4 up is composite and is marked up front.
        for (int i = 4; i <= N; i += 2) {
            is_composite[i] = 1;
        }
        for (int i = 3; i * i <= N; i += 2) {
            if (is_composite[i] == 0) {
                for (int j = i * i; j <= N; j += 2 * i) {
                    is_composite[j] = 1;
                }
            }
        }
        long pi = 0;
        for (int i = 2; i <= N; ++i) {
            if (is_composite[i] == 0) {
                ++pi;
            }
        }
        long total = 0;
        for (int i = 2; i <= N; ++i) {
            if (is_composite[i] == 0) {
                total = (total * 31 + (i % MOD)) % MOD;
            }
        }
        System.out.println(pi);
        System.out.println(total);
    }
}
