const LEN = 500_000;
const PATLEN = 16;
const MOD = 65521;
const MASK = (1n << 64n) - 1n;

function xsNext(x) {
    let y = x;
    y = y ^ ((y << 13n) & MASK);
    y = y ^ (y >> 7n);
    y = y ^ ((y << 17n) & MASK);
    return y & MASK;
}

let r = 86420n;
const text = new Int32Array(LEN);
for (let i = 0; i < LEN; ++i) {
    r = xsNext(r);
    text[i] = Number(r % 4n);
}

const pattern = new Int32Array(PATLEN);
for (let p = 0; p < PATLEN; ++p) {
    r = xsNext(r);
    pattern[p] = Number(r % 4n);
}

const plants = [1000, 100000, 250000, 499000];
for (let plant = 0; plant < plants.length; ++plant) {
    const pos = plants[plant];
    for (let k = 0; k < PATLEN; ++k) {
        text[pos + k] = pattern[k];
    }
}

const pi = new Int32Array(PATLEN);
let pk = 0;
for (let i = 1; i < PATLEN; ++i) {
    while (pk > 0 && pattern[pk] !== pattern[i]) {
        pk = pi[pk - 1];
    }
    if (pattern[pk] === pattern[i]) ++pk;
    pi[i] = pk;
}

let total = 0;
for (let f = 0; f < PATLEN; ++f) {
    total = (total * 31 + pi[f]) % MOD;
}

let count = 0;
let j = 0;
for (let i = 0; i < LEN; ++i) {
    while (j > 0 && text[i] !== pattern[j]) {
        j = pi[j - 1];
    }
    if (text[i] === pattern[j]) ++j;
    if (j === PATLEN) {
        ++count;
        total = (total * 31 + ((i - PATLEN + 1) % MOD)) % MOD;
        j = pi[j - 1];
    }
}
total = (total * 31 + count) % MOD;

console.log(count);
console.log(total);
