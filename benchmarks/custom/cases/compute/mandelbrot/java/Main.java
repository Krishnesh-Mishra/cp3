// mandelbrot (java entry) -- 600x600 Mandelbrot escape-time grid folded per row.

public class Main {
    static final int SIZE = 600;
    static final int MAX_ITER = 50;
    static final int MOD = 65521;

    public static void main(String[] args) {
        int total = 0;
        for (int y = 0; y < SIZE; ++y) {
            double ci = (2.0 * y / SIZE) - 1.0;
            int rowInside = 0;
            for (int x = 0; x < SIZE; ++x) {
                double cr = (1.5 * x / SIZE) - 1.5;
                double zr = 0.0;
                double zi = 0.0;
                int iter = 0;
                while (iter < MAX_ITER && zr * zr + zi * zi <= 4.0) {
                    double tmp = zr;
                    zr = zr * zr - zi * zi + cr;
                    zi = 2.0 * tmp * zi + ci;
                    iter = iter + 1;
                }
                if (iter == MAX_ITER) {
                    rowInside = rowInside + 1;
                }
            }
            total = (total * 31 + (rowInside % MOD)) % MOD;
        }
        System.out.println(SIZE);
        System.out.println(total);
    }
}
