import std;

// string-builder (goose entry) -- hand-written Builder over a
// growable code array: appends 100000 pieces of 6 codes each (a
// letter code and five digit codes from an xorshift64 stream seeded
// with 2468), folding a snapshot every 10000 pieces and the full
// buffer at the end, then rebuilds the first 1000 pieces by hand
// copying into a fresh array each step (quadratic concat) and folds
// that too. Same workload and same output as every other entry.
// Codes are stored as ints; no string type is involved. Goose has no
// classes or methods, so the Builder is a plain struct whose growable
// buffer field is mutated by free functions taking Builder&; the
// concat step assigns copy(t) because a resizable value cannot be
// moved implicitly.

const SEED: u64 = 2468;
const PIECES: i64 = 100000;
const SNAP_EVERY: i64 = 10000;
const CONCAT_PIECES: i64 = 1000;
const MOD: i64 = 65521;

struct Builder {
    buf: i64[>..],
}

fn appendCode(b: Builder&, code: i64) {
    b.buf.push(code);
}

fn appendPiece(b: Builder&, piece: i64[:]) {
    for i in piece.len {
        appendCode(b, piece[i]);
    }
}

fn toCodes(b: Builder&) -> i64[:] {
    return b.buf;
}

fn xs_next(x: u64) -> u64 {
    var y = x;
    y = y ^ (y << 13);
    y = y ^ (y >> 7);
    y = y ^ (y << 17);
    return y;
}

// Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
fn foldRange(codes: i64[:], lo: i64, hi: i64) -> i64 {
    var hash: i64 = 0;
    var i: i64 = lo;
    while i < hi {
        hash = (hash * 31 + codes[i]) % MOD;
        i += 1;
    }
    return hash;
}

fn main() {
    var total: i64 = 0;
    var state: u64 = SEED;
    var b = Builder { buf: [] };
    for p in PIECES {
        var piece: i64[>..] = [];
        state = xs_next(state);
        piece.push(97 + ((state % 26) as i64));
        for k in 5 {
            state = xs_next(state);
            piece.push(48 + ((state % 10) as i64));
        }
        appendPiece(b, piece);
        if (p + 1) % SNAP_EVERY == 0 {
            let snapLen: i64 = b.buf.len;
            total = (total * 31 + (snapLen % MOD)) % MOD;
            total = (total * 31 + foldRange(toCodes(b), snapLen - 16, snapLen)) % MOD;
        }
    }

    let finalLen: i64 = b.buf.len;
    total = (total * 31 + (finalLen % MOD)) % MOD;
    total = (total * 31 + foldRange(toCodes(b), 0, finalLen)) % MOD;

    // Concat phase: regenerate the same stream from the seed and
    // rebuild its first CONCAT_PIECES pieces by hand copying into a
    // fresh array each step.
    state = SEED;
    var s: i64[>..] = [];
    for q in CONCAT_PIECES {
        var piece: i64[>..] = [];
        state = xs_next(state);
        piece.push(97 + ((state % 26) as i64));
        for k in 5 {
            state = xs_next(state);
            piece.push(48 + ((state % 10) as i64));
        }
        var t: i64[>..] = [];
        for i in s.len {
            t.push(s[i]);
        }
        for i in piece.len {
            t.push(piece[i]);
        }
        s = copy(t);
    }

    let concatLen: i64 = s.len;
    total = (total * 31 + (concatLen % MOD)) % MOD;
    total = (total * 31 + foldRange(s, 0, concatLen)) % MOD;

    print(finalLen);
    print(total);
}
