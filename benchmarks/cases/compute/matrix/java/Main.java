// matrix (java entry) -- naive i-j-k matrix multiply and transpose.
// Flat long[] arrays in row-major order (index i * N + j).

public class Main {
    private static final int N = 128;
    private static final int NN = N * N;
    private static final long MOD = 65521L;

    public static void main(String[] args) {
        long[] a = new long[NN];
        long[] b = new long[NN];
        long[] c = new long[NN];
        long[] ct = new long[NN];

        for (int i = 0; i < N; i++) {
            for (int j = 0; j < N; j++) {
                a[i * N + j] = ((i * 31 + j * 7 + 3) % 10007) - 5000;
                b[i * N + j] = ((i * 17 + j * 13 + 11) % 10007) - 5000;
            }
        }

        for (int i = 0; i < N; i++) {
            for (int j = 0; j < N; j++) {
                for (int k = 0; k < N; k++) {
                    c[i * N + j] += a[i * N + k] * b[k * N + j];
                }
            }
        }

        long total = 0;
        for (int idx = 0; idx < NN; idx++) {
            long v = ((c[idx] % MOD) + MOD) % MOD;
            total = (total * 31 + v) % MOD;
        }

        for (int i = 0; i < N; i++) {
            for (int j = 0; j < N; j++) {
                ct[j * N + i] = c[i * N + j];
            }
        }

        for (int idx = 0; idx < NN; idx++) {
            long v = ((ct[idx] % MOD) + MOD) % MOD;
            total = (total * 31 + v) % MOD;
        }

        System.out.println(N);
        System.out.println(total);
    }
}
