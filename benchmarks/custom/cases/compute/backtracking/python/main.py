"""backtracking (python entry) -- Phase A: count N-Queens solutions for
N = 12 by recursive backtracking. Phase B: solve a 9x9 Sudoku (54 givens,
27 cleared) by recursive backtracking in row-major order. Both solvers are
hand-written; no library constraint solver is used. Folds use MOD = 65521.

Run:   python main.py

Expected stdout (2 lines): 14200 then 27860.
"""

MOD = 65521

# N-Queens occupancy: cols[col], diag1[row + col], diag2[row - col + 11].
cols = [False] * 12
diag1 = [False] * 23
diag2 = [False] * 23
solutions = 0
calls = 0


def place(row):
    global solutions, calls
    calls += 1
    if row == 12:
        solutions += 1
        return
    for col in range(12):
        if not cols[col] and not diag1[row + col] and not diag2[row - col + 11]:
            cols[col] = True
            diag1[row + col] = True
            diag2[row - col + 11] = True
            place(row + 1)
            cols[col] = False
            diag1[row + col] = False
            diag2[row - col + 11] = False


# Sudoku grid, flat row-major (index r * 9 + c); 0 means empty.
grid = [0] * 81
assignments = 0
backtracks = 0


def valid_sudoku(r, c, d):
    for k in range(9):
        if grid[r * 9 + k] == d:
            return False
    for k in range(9):
        if grid[k * 9 + c] == d:
            return False
    br = (r // 3) * 3
    bc = (c // 3) * 3
    for rr in range(br, br + 3):
        for cc in range(bc, bc + 3):
            if grid[rr * 9 + cc] == d:
                return False
    return True


def solve_sudoku():
    global assignments, backtracks
    idx = -1
    for i in range(81):
        if grid[i] == 0:
            idx = i
            break
    if idx == -1:
        return True
    r = idx // 9
    c = idx % 9
    for d in range(1, 10):
        if valid_sudoku(r, c, d):
            grid[idx] = d
            assignments += 1
            if solve_sudoku():
                return True
            grid[idx] = 0
            backtracks += 1
    return False


def main():
    total = 0

    # Phase A: N-Queens, N = 12.
    place(0)
    total = (total * 31 + (solutions % MOD)) % MOD

    # Phase B: build the puzzle from the pattern grid, clearing (r * 9 + c) % 3 == 0.
    for r in range(9):
        for c in range(9):
            v = ((r * 3 + r // 3 + c) % 9) + 1
            if (r * 9 + c) % 3 == 0:
                v = 0
            grid[r * 9 + c] = v
    solved = solve_sudoku()
    total = (total * 31 + (assignments % MOD)) % MOD
    for i in range(81):
        total = (total * 31 + (grid[i] % MOD)) % MOD
    total = (total * 31 + (backtracks % MOD)) % MOD

    print(solutions)
    print(total)


if __name__ == "__main__":
    main()
