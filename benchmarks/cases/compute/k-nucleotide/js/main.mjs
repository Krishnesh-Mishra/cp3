// k-nucleotide (js entry) -- deterministic k-mer counting over a
// generated base sequence. Counts live in a hand-written array indexed
// by the base-4 code of each k-mer; no built-in associative/object
// table is used.
//
// u64 arithmetic is BigInt: every left shift in xs_next is masked back
// to 64 bits with & ((1n<<64n)-1n), written MASK below. Sequence codes,
// counts and folds (all small) are plain Numbers.
//
// Run: node main.mjs
//
// Expected output: 200000 then 32755.

const LEN = 200000;
const MOD = 65521;

const MASK = (1n << 64n) - 1n;

function xs_next(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

let r = 99991n;
const seq = new Array(LEN);
for (let i = 0; i < LEN; i++) {
    r = xs_next(r);
    seq[i] = Number(r % 4n);
}

let total = 0;
for (let k = 1; k <= 4; k++) {
    let size = 1;
    for (let t0 = 0; t0 < k; t0++) {
        size = size * 4;
    }
    const counts = new Array(size).fill(0);
    for (let pos = 0; pos <= LEN - k; pos++) {
        let idx = 0;
        for (let t = 0; t < k; t++) {
            idx = idx * 4 + seq[pos + t];
        }
        counts[idx] += 1;
    }
    let maxIdx = 0;
    let maxCount = 0;
    for (let sIdx = 0; sIdx < size; sIdx++) {
        if (counts[sIdx] > maxCount) {
            maxCount = counts[sIdx];
            maxIdx = sIdx;
        }
    }
    for (let f = 0; f < size; f++) {
        total = (total * 31 + (counts[f] % MOD)) % MOD;
    }
    total = (total * 31 + maxIdx) % MOD;
    total = (total * 31 + (maxCount % MOD)) % MOD;
}

console.log(LEN);
console.log(total);
