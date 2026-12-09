// backtracking (js entry) -- Phase A: count N-Queens solutions for N = 12 by
// recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens, 27 cleared)
// by recursive backtracking in row-major order. Both solvers are hand-written;
// no library constraint solver is used. Folds use MOD = 65521.
//
// Run: node main.mjs
//
// Expected stdout (2 lines): 14200 then 27860.

const MOD = 65521;

// N-Queens occupancy: cols[col], diag1[row + col], diag2[row - col + 11].
const cols = new Array(12).fill(false);
const diag1 = new Array(23).fill(false);
const diag2 = new Array(23).fill(false);
let solutions = 0;
let calls = 0;

function place(row) {
  calls += 1;
  if (row === 12) {
    solutions += 1;
    return;
  }
  for (let col = 0; col < 12; col++) {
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
const grid = new Array(81).fill(0);
let assignments = 0;
let backtracks = 0;

function validSudoku(r, c, d) {
  for (let k = 0; k < 9; k++) {
    if (grid[r * 9 + k] === d) return false;
  }
  for (let k = 0; k < 9; k++) {
    if (grid[k * 9 + c] === d) return false;
  }
  const br = Math.floor(r / 3) * 3;
  const bc = Math.floor(c / 3) * 3;
  for (let rr = br; rr < br + 3; rr++) {
    for (let cc = bc; cc < bc + 3; cc++) {
      if (grid[rr * 9 + cc] === d) return false;
    }
  }
  return true;
}

function solveSudoku() {
  let idx = -1;
  for (let i = 0; i < 81; i++) {
    if (grid[i] === 0) { idx = i; break; }
  }
  if (idx === -1) return true;
  const r = Math.floor(idx / 9);
  const c = idx % 9;
  for (let d = 1; d <= 9; d++) {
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

let total = 0;

// Phase A: N-Queens, N = 12.
place(0);
total = (total * 31 + (solutions % MOD)) % MOD;

// Phase B: build the puzzle from the pattern grid, clearing (r * 9 + c) % 3 == 0.
for (let r = 0; r < 9; r++) {
  for (let c = 0; c < 9; c++) {
    let v = ((r * 3 + Math.floor(r / 3) + c) % 9) + 1;
    if ((r * 9 + c) % 3 === 0) v = 0;
    grid[r * 9 + c] = v;
  }
}
const solved = solveSudoku();
total = (total * 31 + (assignments % MOD)) % MOD;
for (let i = 0; i < 81; i++) {
  total = (total * 31 + (grid[i] % MOD)) % MOD;
}
total = (total * 31 + (backtracks % MOD)) % MOD;

console.log(solutions);
console.log(total);
