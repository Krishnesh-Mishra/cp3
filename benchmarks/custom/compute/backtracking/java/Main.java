// backtracking (java entry) -- Phase A: count N-Queens solutions for N = 12 by
// recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens, 27 cleared)
// by recursive backtracking in row-major order. Both solvers are hand-written;
// no library constraint solver is used. Folds use MOD = 65521.
//
// Expected stdout (2 lines): 14200 then 27860.

public class Main {
    private static final long MOD = 65521;

    // N-Queens occupancy: cols[col], diag1[row + col], diag2[row - col + 11].
    private static final boolean[] cols = new boolean[12];
    private static final boolean[] diag1 = new boolean[23];
    private static final boolean[] diag2 = new boolean[23];
    private static long solutions = 0;
    private static long calls = 0;

    private static void place(int row) {
        calls += 1;
        if (row == 12) {
            solutions += 1;
            return;
        }
        for (int col = 0; col < 12; col++) {
            if (!cols[col] && !diag1[row + col] && !diag2[row - col + 11]) {
                cols[col] = true;
                diag1[row + col] = true;
                diag2[row - col + 11] = true;
                place(row + 1);
                cols[col] = false;
                diag1[row + col] = false;
                diag2[row - col + 11] = false;
            }
        }
    }

    // Sudoku grid, flat row-major (index r * 9 + c); 0 means empty.
    private static final int[] grid = new int[81];
    private static long assignments = 0;
    private static long backtracks = 0;

    private static boolean validSudoku(int r, int c, int d) {
        for (int k = 0; k < 9; k++) {
            if (grid[r * 9 + k] == d) return false;
        }
        for (int k = 0; k < 9; k++) {
            if (grid[k * 9 + c] == d) return false;
        }
        int br = (r / 3) * 3;
        int bc = (c / 3) * 3;
        for (int rr = br; rr < br + 3; rr++) {
            for (int cc = bc; cc < bc + 3; cc++) {
                if (grid[rr * 9 + cc] == d) return false;
            }
        }
        return true;
    }

    private static boolean solveSudoku() {
        int idx = -1;
        for (int i = 0; i < 81; i++) {
            if (grid[i] == 0) { idx = i; break; }
        }
        if (idx == -1) return true;
        int r = idx / 9;
        int c = idx % 9;
        for (int d = 1; d <= 9; d++) {
            if (validSudoku(r, c, d)) {
                grid[idx] = d;
                assignments += 1;
                if (solveSudoku()) return true;
                grid[idx] = 0;
                backtracks += 1;
            }
        }
        return false;
    }

    public static void main(String[] args) {
        long total = 0;

        // Phase A: N-Queens, N = 12.
        place(0);
        total = (total * 31 + (solutions % MOD)) % MOD;

        // Phase B: build the puzzle from the pattern grid, clearing (r * 9 + c) % 3 == 0.
        for (int r = 0; r < 9; r++) {
            for (int c = 0; c < 9; c++) {
                int v = ((r * 3 + r / 3 + c) % 9) + 1;
                if ((r * 9 + c) % 3 == 0) v = 0;
                grid[r * 9 + c] = v;
            }
        }
        boolean solved = solveSudoku();
        total = (total * 31 + (assignments % MOD)) % MOD;
        for (int i = 0; i < 81; i++) {
            total = (total * 31 + (grid[i] % MOD)) % MOD;
        }
        total = (total * 31 + (backtracks % MOD)) % MOD;

        System.out.println(solutions);
        System.out.println(total);
    }
}
