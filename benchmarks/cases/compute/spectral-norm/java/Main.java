// spectral-norm (java entry) -- power iteration for the largest singular value.
// Flat double[] arrays; A(i, j) is evaluated on the fly in the inner loops.

public class Main {
    private static final int N = 400;
    private static final int ITERS = 10;
    private static final long MOD = 65521L;

    static double A(int i, int j) {
        int den = (((i + j) * (i + j + 1)) / 2) + i + 1;
        return 1.0 / (double) den;
    }

    public static void main(String[] args) {
        double[] u = new double[N];
        double[] v = new double[N];
        for (int i = 0; i < N; i++) {
            u[i] = 1.0;
        }

        for (int it = 0; it < ITERS; it++) {
            for (int i = 0; i < N; i++) {
                double s = 0.0;
                for (int j = 0; j < N; j++) {
                    s += A(j, i) * u[j];
                }
                v[i] = s;
            }
            for (int i = 0; i < N; i++) {
                double s = 0.0;
                for (int j = 0; j < N; j++) {
                    s += A(i, j) * v[j];
                }
                u[i] = s;
            }
        }

        double ss = 0.0;
        for (int i = 0; i < N; i++) {
            ss += u[i] * u[i];
        }
        double norm = Math.sqrt(ss);

        long total = 0;
        long q = (long) (norm * 1e12);
        total = (total * 31 + (q % MOD)) % MOD;
        for (int i = 0; i < N; i++) {
            long t = (long) (Math.abs(u[i]) * 1e9) % MOD;
            total = (total * 31 + t) % MOD;
        }

        System.out.println(N);
        System.out.println(total);
    }
}
