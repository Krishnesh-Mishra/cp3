const LEN = 1000000;
const MOD = 65521;

const MASK64 = 0xFFFFFFFFFFFFFFFFn;
function xs_next(x) {
    x ^= (x << 13n) & MASK64;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK64;
    return x & MASK64;
}

class CharIter {
    constructor(arr, index) {
        this.arr = arr;
        this.index = index;
    }

    hasNext() {
        return this.index < this.arr.length;
    }

    next() {
        const v = this.arr[this.index];
        this.index += 1;
        return v;
    }
}

let r = 97531n;
const codes = [];
for (let i = 0; i < LEN; ++i) {
    r = xs_next(r);
    codes.push(97 + Number(r % 26n));
}

let total = 0;
let vowels = 0;

// Style 1: index loop.
for (let i = 0; i < LEN; ++i) {
    const code = codes[i];
    total = (total * 31 + code) % MOD;
    if (code === 97 || code === 101 || code === 105 || code === 111 || code === 117) {
        vowels += 1;
    }
}
total = (total * 31 + vowels) % MOD;

// Style 2: iterator object.
vowels = 0;
const charIter = new CharIter(codes, 0);
while (charIter.hasNext()) {
    const code = charIter.next();
    total = (total * 31 + code) % MOD;
    if (code === 97 || code === 101 || code === 105 || code === 111 || code === 117) {
        vowels += 1;
    }
}
total = (total * 31 + vowels) % MOD;

// Style 3: reverse index loop.
vowels = 0;
for (let i = LEN - 1; i >= 0; --i) {
    const code = codes[i];
    total = (total * 31 + code) % MOD;
    if (code === 97 || code === 101 || code === 105 || code === 111 || code === 117) {
        vowels += 1;
    }
}
total = (total * 31 + vowels) % MOD;

console.log(LEN);
console.log(total);
