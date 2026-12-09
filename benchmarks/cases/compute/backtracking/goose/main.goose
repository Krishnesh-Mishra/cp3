// backtracking (goose entry) -- Phase A: count N-Queens solutions for N = 12 by
// recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens, 27 cleared)
// by recursive backtracking in row-major order. Both solvers are hand-written;
// no library constraint solver is used. Folds use MOD = 65521.
//
// Build:  goose build -o backtracking.exe main.goose
// Run:    backtracking.exe
//
// Expected stdout (2 lines): 14200 then 27860.
import std;

// N-Queens occupancy: cols[col], diag1[row + col], diag2[row - col + 11].
var cols: bool[>..] = [];
var diag1: bool[>..] = [];
var diag2: bool[>..] = [];
var solutions: i64 = 0;
var calls: i64 = 0;

recursive fn place(row: i64) {
    calls += 1;
    if row == 12 {
        solutions += 1;
        return;
    }
    var col: i64 = 0;
    while col < 12 {
        if cols[col] == false && diag1[row + col] == false && diag2[row - col + 11] == false {
            cols[col] = true;
            diag1[row + col] = true;
            diag2[row - col + 11] = true;
            place(row + 1);
            cols[col] = false;
            diag1[row + col] = false;
            diag2[row - col + 11] = false;
        }
        col += 1;
    }
}

// Sudoku grid, flat row-major (index r * 9 + c); 0 means empty.
var grid: i64[>..] = [];
var assignments: i64 = 0;
var backtracks: i64 = 0;

fn validSudoku(r: i64, c: i64, d: i64) -> bool {
    var k: i64 = 0;
    while k < 9 {
        if grid[r * 9 + k] == d { return false; }
        k += 1;
    }
    k = 0;
    while k < 9 {
        if grid[k * 9 + c] == d { return false; }
        k += 1;
    }
    let br = (r / 3) * 3;
    let bc = (c / 3) * 3;
    var rr = br;
    while rr < br + 3 {
        var cc = bc;
        while cc < bc + 3 {
            if grid[rr * 9 + cc] == d { return false; }
            cc += 1;
        }
        rr += 1;
    }
    return true;
}

recursive fn solveSudoku() -> bool {
    var idx: i64 = -1;
    var i: i64 = 0;
    while i < 81 {
        if grid[i] == 0 {
            idx = i;
            break;
        }
        i += 1;
    }
    if idx == -1 { return true; }
    let r = idx / 9;
    let c = idx % 9;
    var d: i64 = 1;
    while d <= 9 {
        if validSudoku(r, c, d) {
            grid[idx] = d;
            assignments += 1;
            if solveSudoku() { return true; }
            grid[idx] = 0;
            backtracks += 1;
        }
        d += 1;
    }
    return false;
}

fn main() {
    for i in 12 { cols.push(false); }
    for i in 23 {
        diag1.push(false);
        diag2.push(false);
    }
    for i in 81 { grid.push(0); }

    var total: i64 = 0;

    // Phase A: N-Queens, N = 12.
    place(0);
    total = (total * 31 + (solutions % 65521)) % 65521;

    // Phase B: build the puzzle from the pattern grid, clearing (r * 9 + c) % 3 == 0.
    var r: i64 = 0;
    while r < 9 {
        var c: i64 = 0;
        while c < 9 {
            var v = ((r * 3 + r / 3 + c) % 9) + 1;
            if (r * 9 + c) % 3 == 0 { v = 0; }
            grid[r * 9 + c] = v;
            c += 1;
        }
        r += 1;
    }
    let solved = solveSudoku();
    total = (total * 31 + (assignments % 65521)) % 65521;
    var gi: i64 = 0;
    while gi < 81 {
        total = (total * 31 + (grid[gi] % 65521)) % 65521;
        gi += 1;
    }
    total = (total * 31 + (backtracks % 65521)) % 65521;

    print(solutions);
    print(total);
}
