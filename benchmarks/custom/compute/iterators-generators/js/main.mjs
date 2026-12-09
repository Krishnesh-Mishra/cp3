// iterators-generators (js entry) -- three hand-written iterator objects
// consumed by explicit while (hasNext()) loops: an array iterator, a
// Fibonacci generator-style iterator, and a range iterator. Same workload,
// protocol and output as every other entry (expected lines in the README).
// No generator functions are used for the measured phases; BigInt is used
// only for the 64-bit xorshift generation, as in sum-array.
//
// Run: node main.mjs

const N = 500000;
const FIB_COUNT = 100000;
const RANGE_STEP = 7;
const RANGE_END = 1000000;
const MOD = 65521;
const FIB_MOD = 1000003;

const MASK64 = 0xFFFFFFFFFFFFFFFFn;
function xs_next(x) {
    x ^= (x << 13n) & MASK64;
    x ^= x >> 7n;
    x ^= (x << 17n) & MASK64;
    return x & MASK64;
}

class ArrayIter {
    constructor(arr, index, limit) {
        this.arr = arr;
        this.index = index;
        this.limit = limit;
    }

    hasNext() {
        return this.index < this.limit;
    }

    next() {
        const v = this.arr[this.index];
        this.index += 1;
        return v;
    }
}

class FibIter {
    constructor(a, b, left) {
        this.a = a;
        this.b = b;
        this.left = left;
    }

    hasNext() {
        return this.left > 0;
    }

    next() {
        const v = this.a;
        const na = this.b;
        const nb = (this.a + this.b) % FIB_MOD;
        this.a = na;
        this.b = nb;
        this.left -= 1;
        return v;
    }
}

class RangeIter {
    constructor(cur, step, end) {
        this.cur = cur;
        this.step = step;
        this.end = end;
    }

    hasNext() {
        return this.cur < this.end;
    }

    next() {
        const v = this.cur;
        this.cur += this.step;
        return v;
    }
}

let r = 12345n;
const arr = [];
for (let i = 0; i < N; ++i) {
    r = xs_next(r);
    arr.push(Number(r % 100000n));
}

let consumed = 0;
let total = 0;

const arrayIter = new ArrayIter(arr, 0, N);
while (arrayIter.hasNext()) {
    const v = arrayIter.next();
    consumed += 1;
    total = (total * 31 + (v % MOD)) % MOD;
}

const fibIter = new FibIter(0, 1, FIB_COUNT);
while (fibIter.hasNext()) {
    const v = fibIter.next();
    consumed += 1;
    total = (total * 31 + (v % MOD)) % MOD;
}

const rangeIter = new RangeIter(0, RANGE_STEP, RANGE_END);
while (rangeIter.hasNext()) {
    const v = rangeIter.next();
    consumed += 1;
    total = (total * 31 + (v % MOD)) % MOD;
}

console.log(consumed);
console.log(total);
