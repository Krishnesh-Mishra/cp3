const LEN = 200000;
const MOD = 65521;
const MASK = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

let state = 31337n;
const seq = new Int32Array(LEN);
for (let i = 0; i < LEN; ++i) {
    state = xs_next(state);
    seq[i] = Number(state % 4n);
}

const counts = new Int32Array(4);
let total = 0;
for (let pos = LEN - 1; pos >= 0; --pos) {
    const c = 3 - seq[pos];
    total = (total * 31 + c) % MOD;
    counts[c]++;
}
for (let i = 0; i < 4; ++i) {
    total = (total * 31 + (counts[i] % MOD)) % MOD;
}

console.log(LEN);
console.log(total);
