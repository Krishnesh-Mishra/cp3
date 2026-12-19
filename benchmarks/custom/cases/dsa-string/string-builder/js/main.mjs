// string-builder -- hand-written Builder over a growable code array:
// appends 100000 pieces of 6 codes each (a letter code and five digit
// codes from an xorshift64 stream seeded with 2468), folding a
// snapshot every 10000 pieces and the full buffer at the end, then
// rebuilds the first 1000 pieces by hand copying into a fresh array
// each step (quadratic concat) and folds that too. Codes are stored
// as ints; no string type is involved.

const SEED = 2468;
const PIECES = 100000;
const SNAP_EVERY = 10000;
const CONCAT_PIECES = 1000;
const MOD = 65521;
const MASK = 0xFFFFFFFFFFFFFFFFn;

class Builder {
    constructor() {
        this.buf = [];
    }

    appendCode(code) {
        this.buf.push(code);
    }

    appendPiece(piece) {
        for (const code of piece) {
            this.appendCode(code);
        }
    }

    toCodes() {
        return this.buf;
    }
}

function xsNext(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

// Rolling fold over codes[lo..hi]: h = (h * 31 + code) % MOD per code.
function foldRange(codes, lo, hi) {
    let hash = 0;
    for (let i = lo; i < hi; ++i) {
        hash = (hash * 31 + codes[i]) % MOD;
    }
    return hash;
}

let total = 0;
let state = BigInt(SEED);
const b = new Builder();
for (let p = 0; p < PIECES; ++p) {
    const piece = [];
    state = xsNext(state);
    piece.push(97 + Number(state % 26n));
    for (let k = 0; k < 5; ++k) {
        state = xsNext(state);
        piece.push(48 + Number(state % 10n));
    }
    b.appendPiece(piece);
    if ((p + 1) % SNAP_EVERY === 0) {
        const snapshot = b.toCodes();
        const snapLen = snapshot.length;
        total = (total * 31 + (snapLen % MOD)) % MOD;
        total = (total * 31 + foldRange(snapshot, snapLen - 16, snapLen)) % MOD;
    }
}

const finalLen = b.toCodes().length;
total = (total * 31 + (finalLen % MOD)) % MOD;
total = (total * 31 + foldRange(b.toCodes(), 0, finalLen)) % MOD;

// Concat phase: regenerate the same stream from the seed and rebuild
// its first CONCAT_PIECES pieces by hand copying into a fresh array
// each step.
state = BigInt(SEED);
let s = [];
for (let q = 0; q < CONCAT_PIECES; ++q) {
    const piece = [];
    state = xsNext(state);
    piece.push(97 + Number(state % 26n));
    for (let k = 0; k < 5; ++k) {
        state = xsNext(state);
        piece.push(48 + Number(state % 10n));
    }
    const t = [];
    for (const code of s) {
        t.push(code);
    }
    for (const code of piece) {
        t.push(code);
    }
    s = t;
}

const concatLen = s.length;
total = (total * 31 + (concatLen % MOD)) % MOD;
total = (total * 31 + foldRange(s, 0, concatLen)) % MOD;

console.log(finalLen);
console.log(total);
