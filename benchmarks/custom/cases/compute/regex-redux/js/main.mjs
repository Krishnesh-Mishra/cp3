const LEN = 200000;
const MOD = 65521;
const MASK = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

// Generate LEN codes 0..7 from the xorshift64 stream seeded with
// 2718: the base code is next % 4 (a, c, g, t), and every 1000th
// position draws again and overrides with 4 + (next % 4)
// (b, d, h, v).
const codes = new Int32Array(LEN);
let state = 2718n;
for (let pos = 0; pos < LEN; ++pos) {
    state = xs_next(state);
    let code = Number(state % 4n);
    if (pos % 1000 === 999) {
        state = xs_next(state);
        code = 4 + Number(state % 4n);
    }
    codes[pos] = code;
}

let total = 0;

// Phase 1: count each code 0..7 over the text and fold the counts.
const counts = new Int32Array(8);
for (let i = 0; i < LEN; ++i) {
    const code = codes[i];
    counts[code] = counts[code] + 1;
}
for (let c = 0; c < 8; ++c) {
    total = (total * 31 + (counts[c] % MOD)) % MOD;
}

// Phase 2: hand-filter, keeping only codes 0..3 and dropping 4..7;
// fold each kept code in order, then the drop count.
const filtered = [];
let replacements = 0;
for (let j = 0; j < LEN; ++j) {
    const code = codes[j];
    if (code >= 0 && code <= 3) {
        filtered.push(code);
    } else {
        replacements = replacements + 1;
    }
}
for (let k = 0; k < filtered.length; ++k) {
    total = (total * 31 + filtered[k]) % MOD;
}
total = (total * 31 + replacements) % MOD;

// Phase 3: recount codes 0..3 over the filtered array and fold.
const recount = new Int32Array(4);
for (let m = 0; m < filtered.length; ++m) {
    const code = filtered[m];
    recount[code] = recount[code] + 1;
}
for (let r = 0; r < 4; ++r) {
    total = (total * 31 + (recount[r] % MOD)) % MOD;
}

console.log(LEN);
console.log(total);
