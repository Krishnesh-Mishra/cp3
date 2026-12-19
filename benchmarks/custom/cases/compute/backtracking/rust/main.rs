// backtracking (rust entry) -- Phase A: count N-Queens solutions for N = 12 by
// recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens, 27 cleared)
// by recursive backtracking in row-major order. Both solvers are hand-written;
// no library constraint solver is used. Folds use MOD = 65521.
//
// Build:  rustc --target x86_64-pc-windows-gnu -C opt-level=3 -o backtracking.exe main.rs
// Run:    backtracking.exe
//
// Expected stdout (2 lines): 14200 then 27860.

const MOD: i64 = 65521;

struct Solver {
    // N-Queens occupancy: cols[col], diag1[row + col], diag2[row - col + 11].
    cols: [bool; 12],
    diag1: [bool; 23],
    diag2: [bool; 23],
    solutions: i64,
    calls: i64,
    // Sudoku grid, flat row-major (index r * 9 + c); 0 means empty.
    grid: [i64; 81],
    assignments: i64,
    backtracks: i64,
}

impl Solver {
    fn place(&mut self, row: i64) {
        self.calls += 1;
        if row == 12 {
            self.solutions += 1;
            return;
        }
        let mut col: i64 = 0;
        while col < 12 {
            let d1 = (row + col) as usize;
            let d2 = (row - col + 11) as usize;
            if !self.cols[col as usize] && !self.diag1[d1] && !self.diag2[d2] {
                self.cols[col as usize] = true;
                self.diag1[d1] = true;
                self.diag2[d2] = true;
                self.place(row + 1);
                self.cols[col as usize] = false;
                self.diag1[d1] = false;
                self.diag2[d2] = false;
            }
            col += 1;
        }
    }

    fn valid_sudoku(&self, r: i64, c: i64, d: i64) -> bool {
        let mut k: i64 = 0;
        while k < 9 {
            if self.grid[(r * 9 + k) as usize] == d {
                return false;
            }
            k += 1;
        }
        k = 0;
        while k < 9 {
            if self.grid[(k * 9 + c) as usize] == d {
                return false;
            }
            k += 1;
        }
        let br = (r / 3) * 3;
        let bc = (c / 3) * 3;
        let mut rr = br;
        while rr < br + 3 {
            let mut cc = bc;
            while cc < bc + 3 {
                if self.grid[(rr * 9 + cc) as usize] == d {
                    return false;
                }
                cc += 1;
            }
            rr += 1;
        }
        true
    }

    fn solve_sudoku(&mut self) -> bool {
        let mut idx: i64 = -1;
        let mut i: i64 = 0;
        while i < 81 {
            if self.grid[i as usize] == 0 {
                idx = i;
                break;
            }
            i += 1;
        }
        if idx == -1 {
            return true;
        }
        let r = idx / 9;
        let c = idx % 9;
        let mut d: i64 = 1;
        while d <= 9 {
            if self.valid_sudoku(r, c, d) {
                self.grid[idx as usize] = d;
                self.assignments += 1;
                if self.solve_sudoku() {
                    return true;
                }
                self.grid[idx as usize] = 0;
                self.backtracks += 1;
            }
            d += 1;
        }
        false
    }
}

fn main() {
    let mut solver = Solver {
        cols: [false; 12],
        diag1: [false; 23],
        diag2: [false; 23],
        solutions: 0,
        calls: 0,
        grid: [0; 81],
        assignments: 0,
        backtracks: 0,
    };

    let mut total: i64 = 0;

    // Phase A: N-Queens, N = 12.
    solver.place(0);
    total = (total * 31 + (solver.solutions % MOD)) % MOD;

    // Phase B: build the puzzle from the pattern grid, clearing (r * 9 + c) % 3 == 0.
    let mut r: i64 = 0;
    while r < 9 {
        let mut c: i64 = 0;
        while c < 9 {
            let mut v = ((r * 3 + r / 3 + c) % 9) + 1;
            if (r * 9 + c) % 3 == 0 {
                v = 0;
            }
            solver.grid[(r * 9 + c) as usize] = v;
            c += 1;
        }
        r += 1;
    }
    let solved = solver.solve_sudoku();
    let _ = solved;
    total = (total * 31 + (solver.assignments % MOD)) % MOD;
    let mut i: i64 = 0;
    while i < 81 {
        total = (total * 31 + (solver.grid[i as usize] % MOD)) % MOD;
        i += 1;
    }
    total = (total * 31 + (solver.backtracks % MOD)) % MOD;

    println!("{}", solver.solutions);
    println!("{}", total);
}
