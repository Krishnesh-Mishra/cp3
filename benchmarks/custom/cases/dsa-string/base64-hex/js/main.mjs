// base64-hex (js entry) -- hand hex encode, hand base64 encode, tail
// padding and hand base64 decode over LEN bytes from xorshift64 seeded
// with 11223. No library base64/hex codec is used anywhere; the
// xorshift64 stream is kept in BigInt, as in the
// other entries, because JS bitwise operators are 32-bit.
//
// Run:    node main.mjs

const LEN = 300003;
const MOD = 65521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;
const ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

function xsNext(x) {
    let y = x;
    y ^= (y << 13n) & MASK64;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK64;
    return y & MASK64;
}

const bytes = new Array(LEN);
let state = 11223n;
for (let i = 0; i < LEN; ++i) {
    state = xsNext(state);
    bytes[i] = Number(state % 256n);
}

let total = 0;

// Phase 1: hex. The hex table is "0123456789abcdef"; digit d is
// table[d]. Fold each digit value (hi, then lo) itself, 0..15.
for (let i = 0; i < LEN; ++i) {
    const b = bytes[i];
    const hi = (b / 16) | 0;
    const lo = b % 16;
    total = (total * 31 + hi) % MOD;
    total = (total * 31 + lo) % MOD;
}

// Phase 2: base64 encode triples. Fold each alphabet code (ASCII)
// in order; LEN is divisible by 3, so there are no '=' pads here.
for (let i = 0; i < LEN; i += 3) {
    const b0 = bytes[i];
    const b1 = bytes[i + 1];
    const b2 = bytes[i + 2];
    const n = (b0 << 16) | (b1 << 8) | b2;
    const idx0 = (n >> 18) & 63;
    const idx1 = (n >> 12) & 63;
    const idx2 = (n >> 6) & 63;
    const idx3 = n & 63;
    total = (total * 31 + ALPHABET.charCodeAt(idx0)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(idx1)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(idx2)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(idx3)) % MOD;
}

// Phase 3: tail padding. Missing bytes are zero for the index
// computation; pad positions fold '=' (61) instead of a code.
{
    const n1 = 200 << 16;
    const t0 = (n1 >> 18) & 63;
    const t1 = (n1 >> 12) & 63;
    total = (total * 31 + ALPHABET.charCodeAt(t0)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(t1)) % MOD;
    total = (total * 31 + 61) % MOD;
    total = (total * 31 + 61) % MOD;
}
{
    const n2 = (200 << 16) | (201 << 8);
    const t0 = (n2 >> 18) & 63;
    const t1 = (n2 >> 12) & 63;
    const t2 = (n2 >> 6) & 63;
    total = (total * 31 + ALPHABET.charCodeAt(t0)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(t1)) % MOD;
    total = (total * 31 + ALPHABET.charCodeAt(t2)) % MOD;
    total = (total * 31 + 61) % MOD;
}

// Phase 4: hand-decode. Regenerate the Phase 2 indices from the
// bytes identically, decode each triple back to bytes, fold them.
for (let i = 0; i < LEN; i += 3) {
    const b0 = bytes[i];
    const b1 = bytes[i + 1];
    const b2 = bytes[i + 2];
    const n = (b0 << 16) | (b1 << 8) | b2;
    const idx0 = (n >> 18) & 63;
    const idx1 = (n >> 12) & 63;
    const idx2 = (n >> 6) & 63;
    const idx3 = n & 63;
    const d0 = (idx0 << 2) | (idx1 >> 4);
    const d1 = ((idx1 & 15) << 4) | (idx2 >> 2);
    const d2 = ((idx2 & 3) << 6) | idx3;
    total = (total * 31 + d0) % MOD;
    total = (total * 31 + d1) % MOD;
    total = (total * 31 + d2) % MOD;
}

console.log(LEN);
console.log(total);
