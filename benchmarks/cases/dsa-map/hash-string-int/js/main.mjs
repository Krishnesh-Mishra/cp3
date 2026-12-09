// hash-string-int (js entry) -- one hand-written open-addressing table
// (parallel arrays, linear probing) exercised with integer keys, then reset
// and exercised with string keys. No built-in associative/object table is used.
//
// u64 arithmetic is BigInt: every multiplication (and every left shift) is
// masked back to 64 bits with & ((1n<<64n)-1n), written MASK below, which is
// the wrapping-u64 arithmetic the other entries get natively.
//
// Run: node main.mjs
//
// Expected output: 181169 then 34992.

const CAP = 524288;
const CAPMASK = 524287;
const CAPMASK_BIG = 524287n;
const INT_OPS = 200000;
const STR_OPS = 100000;
const MOD = 65521;

const MASK = (1n << 64n) - 1n;
const GOLDEN = 0x9E3779B97F4A7C15n;
const MUL1 = 0xBF58476D1CE4E5B9n;
const MUL2 = 0x94D049BB133111EBn;
const FNV_OFFSET = 14695981039346656037n;
const FNV_PRIME = 1099511628211n;

const used = new Uint8Array(CAP);
const keyInt = new Int32Array(CAP);
const keyHash = new BigUint64Array(CAP);
const val = new Int32Array(CAP);
const strArr = new Array(CAP).fill("");

function xs_next(x) {
    x ^= (x << 13n) & MASK;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK;
    return x & MASK;
}

function hashInt(key) {
    let z = (BigInt(key) + GOLDEN) & MASK;
    z = ((z ^ (z >> 30n)) * MUL1) & MASK;
    z = ((z ^ (z >> 27n)) * MUL2) & MASK;
    return z ^ (z >> 31n);
}

function hashString(s) {
    let h = FNV_OFFSET;
    for (let i = 0; i < s.length; i++) {
        const c = BigInt(s.charCodeAt(i) - 97);
        h = ((h ^ c) * FNV_PRIME) & MASK;
    }
    return h;
}

function putInt(key, value) {
    const h = hashInt(key);
    let idx = Number(h & CAPMASK_BIG);
    while (used[idx] !== 0) {
        if (keyHash[idx] === h && keyInt[idx] === key) {
            val[idx] = value;
            return 0;
        }
        idx = (idx + 1) & CAPMASK;
    }
    used[idx] = 1;
    keyInt[idx] = key;
    keyHash[idx] = h;
    val[idx] = value;
    return 1;
}

function getInt(key) {
    const h = hashInt(key);
    let idx = Number(h & CAPMASK_BIG);
    while (used[idx] !== 0) {
        if (keyHash[idx] === h && keyInt[idx] === key) {
            return val[idx];
        }
        idx = (idx + 1) & CAPMASK;
    }
    return -1;
}

function putString(s, value) {
    const h = hashString(s);
    let idx = Number(h & CAPMASK_BIG);
    while (used[idx] !== 0) {
        if (keyHash[idx] === h && strArr[idx] === s) {
            val[idx] = value;
            return 0;
        }
        idx = (idx + 1) & CAPMASK;
    }
    used[idx] = 1;
    keyHash[idx] = h;
    strArr[idx] = s;
    val[idx] = value;
    return 1;
}

function getString(s) {
    const h = hashString(s);
    let idx = Number(h & CAPMASK_BIG);
    while (used[idx] !== 0) {
        if (keyHash[idx] === h && strArr[idx] === s) {
            return val[idx];
        }
        idx = (idx + 1) & CAPMASK;
    }
    return -1;
}

let r = 12345n;
let distinctInt = 0;
let total = 0;
for (let i = 0; i < INT_OPS; i++) {
    r = xs_next(r);
    const key = Number(r % 1000000n);
    distinctInt += putInt(key, key * 3 + 1);
}
r = 12345n;
for (let i = 0; i < INT_OPS; i++) {
    r = xs_next(r);
    const key = Number(r % 1000000n);
    const found = getInt(key);
    const fv = found < 0 ? 0 : found;
    total = (total * 31 + (fv % MOD)) % MOD;
}
total = (total * 31 + distinctInt) % MOD;

used.fill(0);
let distinctString = 0;
r = 12345n;
for (let i = 0; i < STR_OPS; i++) {
    let s = "";
    let first = 0;
    let last = 0;
    for (let j = 0; j < 8; j++) {
        r = xs_next(r);
        const c = Number(r % 26n);
        if (j === 0) first = c;
        if (j === 7) last = c;
        s += String.fromCharCode(97 + c);
    }
    distinctString += putString(s, first * 100 + last);
}
r = 12345n;
for (let i = 0; i < STR_OPS; i++) {
    let s = "";
    for (let j = 0; j < 8; j++) {
        r = xs_next(r);
        const c = Number(r % 26n);
        s += String.fromCharCode(97 + c);
    }
    const found = getString(s);
    const fv = found < 0 ? 0 : found;
    total = (total * 31 + (fv % MOD)) % MOD;
}
total = (total * 31 + distinctString) % MOD;

console.log(distinctInt);
console.log(total);
