const SEG_LEN = 250000;
const MOD = 65521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xsNext(x) {
    x ^= (x << 13n) & MASK64;
    x &= MASK64;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK64;
    x &= MASK64;
    return x;
}

let state = 12345n;
let total = 0;

// Segment ONE: 250000 random letters, code = next % 26 ('a' + code).
const one = [];
for (let i = 0; i < SEG_LEN; ++i) {
    state = xsNext(state);
    one.push(Number(state % 26n));
}
let countOne = 0;
for (let i = 0; i < SEG_LEN; ++i) {
    total = (total * 31 + one[i]) % MOD;
    ++countOne;
}

// Segment THREE: 250000 residues repeating "acgtacgtac"
// (codes 0, 2, 6, 19, 0, 2, 6, 19, 0, 2); the stream does not advance.
const pattern = [0, 2, 6, 19, 0, 2, 6, 19, 0, 2];
const three = [];
for (let i = 0; i < SEG_LEN; ++i) {
    three.push(pattern[i % 10]);
}
let countThree = 0;
for (let i = 0; i < SEG_LEN; ++i) {
    total = (total * 31 + three[i]) % MOD;
    ++countThree;
}

// Segment TWO: 250000 weighted residues over "acgt" only, drawn from the
// same stream (weights a=30, c=20, g=20, t=30).
const two = [];
for (let i = 0; i < SEG_LEN; ++i) {
    state = xsNext(state);
    const draw = Number(state % 100n);
    let code = 0;
    if (draw < 30) {
        code = 0;
    } else if (draw < 50) {
        code = 2;
    } else if (draw < 70) {
        code = 6;
    } else {
        code = 19;
    }
    two.push(code);
}
let countTwo = 0;
for (let i = 0; i < SEG_LEN; ++i) {
    total = (total * 31 + two[i]) % MOD;
    ++countTwo;
}

console.log(countOne + countThree + countTwo);
console.log(total);
