// string-builder -- hand-written Builder over a growable code array:
// appends 100000 pieces of 6 codes each (a letter code and five digit
// codes from an xorshift64 stream seeded with 2468), folding a
// snapshot every 10000 pieces and the full buffer at the end, then
// rebuilds the first 1000 pieces by hand copying into a fresh array
// each step (quadratic concat) and folds that too. Codes are stored
// as ints; no string type is involved.

const SEED: u64 = 2468;
const PIECES: i64 = 100000;
const SNAP_EVERY: i64 = 10000;
const CONCAT_PIECES: i64 = 1000;
const MOD: i64 = 65521;

struct Builder {
    buf: Vec<i64>,
}

impl Builder {
    fn new() -> Builder {
        Builder { buf: Vec::new() }
    }

    fn append_code(&mut self, code: i64) {
        self.buf.push(code);
    }

    fn append_piece(&mut self, piece: &[i64]) {
        for &code in piece {
            self.append_code(code);
        }
    }

    fn to_codes(&self) -> &[i64] {
        &self.buf
    }
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

// Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
fn fold_range(codes: &[i64], lo: i64, hi: i64) -> i64 {
    let mut hash: i64 = 0;
    let mut i = lo;
    while i < hi {
        hash = (hash * 31 + codes[i as usize]) % MOD;
        i += 1;
    }
    hash
}

fn main() {
    let mut total: i64 = 0;
    let mut state: u64 = SEED;
    let mut b = Builder::new();
    for p in 0..PIECES {
        let mut piece: Vec<i64> = Vec::new();
        state = xs_next(state);
        piece.push(97 + (state % 26) as i64);
        for _k in 0..5 {
            state = xs_next(state);
            piece.push(48 + (state % 10) as i64);
        }
        b.append_piece(&piece);
        if (p + 1) % SNAP_EVERY == 0 {
            let snapshot = b.to_codes();
            let snap_len = snapshot.len() as i64;
            total = (total * 31 + (snap_len % MOD)) % MOD;
            total = (total * 31 + fold_range(snapshot, snap_len - 16, snap_len)) % MOD;
        }
    }

    let final_len = b.to_codes().len() as i64;
    total = (total * 31 + (final_len % MOD)) % MOD;
    total = (total * 31 + fold_range(b.to_codes(), 0, final_len)) % MOD;

    // Concat phase: regenerate the same stream from the seed and
    // rebuild its first CONCAT_PIECES pieces by hand-copying into a
    // fresh array each step.
    state = SEED;
    let mut s: Vec<i64> = Vec::new();
    for _q in 0..CONCAT_PIECES {
        let mut piece: Vec<i64> = Vec::new();
        state = xs_next(state);
        piece.push(97 + (state % 26) as i64);
        for _k in 0..5 {
            state = xs_next(state);
            piece.push(48 + (state % 10) as i64);
        }
        let mut t: Vec<i64> = Vec::new();
        for &code in &s {
            t.push(code);
        }
        for &code in &piece {
            t.push(code);
        }
        s = t;
    }

    let concat_len = s.len() as i64;
    total = (total * 31 + (concat_len % MOD)) % MOD;
    total = (total * 31 + fold_range(&s, 0, concat_len)) % MOD;

    println!("{final_len}\n{total}");
}
