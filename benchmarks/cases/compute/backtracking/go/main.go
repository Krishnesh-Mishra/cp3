// backtracking (go entry) -- Phase A: count N-Queens solutions for N = 12 by
// recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens, 27 cleared)
// by recursive backtracking in row-major order. Both solvers are hand-written;
// no library constraint solver is used. Folds use MOD = 65521.
//
// Build:  go build -o backtracking.exe main.go
// Run:    backtracking.exe
//
// Expected stdout (2 lines): 14200 then 27860.

package main

import "fmt"

const mod = 65521

// N-Queens occupancy: cols[col], diag1[row+col], diag2[row-col+11].
var cols [12]bool
var diag1 [23]bool
var diag2 [23]bool
var solutions int64
var calls int64

func place(row int) {
	calls += 1
	if row == 12 {
		solutions += 1
		return
	}
	for col := 0; col < 12; col++ {
		if !cols[col] && !diag1[row+col] && !diag2[row-col+11] {
			cols[col] = true
			diag1[row+col] = true
			diag2[row-col+11] = true
			place(row + 1)
			cols[col] = false
			diag1[row+col] = false
			diag2[row-col+11] = false
		}
	}
}

// Sudoku grid, flat row-major (index r*9+c); 0 means empty.
var grid [81]int
var assignments int64
var backtracks int64

func validSudoku(r int, c int, d int) bool {
	for k := 0; k < 9; k++ {
		if grid[r*9+k] == d {
			return false
		}
	}
	for k := 0; k < 9; k++ {
		if grid[k*9+c] == d {
			return false
		}
	}
	br := (r / 3) * 3
	bc := (c / 3) * 3
	for rr := br; rr < br+3; rr++ {
		for cc := bc; cc < bc+3; cc++ {
			if grid[rr*9+cc] == d {
				return false
			}
		}
	}
	return true
}

func solveSudoku() bool {
	idx := -1
	for i := 0; i < 81; i++ {
		if grid[i] == 0 {
			idx = i
			break
		}
	}
	if idx == -1 {
		return true
	}
	r := idx / 9
	c := idx % 9
	for d := 1; d <= 9; d++ {
		if validSudoku(r, c, d) {
			grid[idx] = d
			assignments += 1
			if solveSudoku() {
				return true
			}
			grid[idx] = 0
			backtracks += 1
		}
	}
	return false
}

func main() {
	var total int64

	// Phase A: N-Queens, N = 12.
	place(0)
	total = (total*31 + (solutions % mod)) % mod

	// Phase B: build the puzzle from the pattern grid, clearing (r*9+c)%3 == 0.
	for r := 0; r < 9; r++ {
		for c := 0; c < 9; c++ {
			v := ((r*3 + r/3 + c) % 9) + 1
			if (r*9+c)%3 == 0 {
				v = 0
			}
			grid[r*9+c] = v
		}
	}
	solved := solveSudoku()
	_ = solved
	total = (total*31 + (assignments % mod)) % mod
	for i := 0; i < 81; i++ {
		total = (total*31 + (int64(grid[i]) % mod)) % mod
	}
	total = (total*31 + (backtracks % mod)) % mod

	fmt.Println(solutions)
	fmt.Println(total)
}
