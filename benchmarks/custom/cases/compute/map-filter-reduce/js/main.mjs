const N = 1_000_000;
const PASSES = 4;
const MOD = 65521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xsNext(x) {
    let y = x;
    y ^= (y << 13n) & MASK64;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK64;
    return y & MASK64;
}

function mapArr(arr, f) {
    const out = [];
    for (let i = 0; i < arr.length; ++i) {
        out.push(f(arr[i]));
    }
    return out;
}

function filterArr(arr, pred) {
    const out = [];
    for (let i = 0; i < arr.length; ++i) {
        if (pred(arr[i])) {
            out.push(arr[i]);
        }
    }
    return out;
}

function reduceArr(arr, init, f) {
    let acc = init;
    for (let i = 0; i < arr.length; ++i) {
        acc = f(acc, arr[i]);
    }
    return acc;
}

const base = new Array(N);
let r = 12345n;
for (let i = 0; i < N; ++i) {
    r = xsNext(r);
    base[i] = Number(r % 1000n);
}

let total = 0;
for (let pass = 0; pass < PASSES; ++pass) {
    const mapped = mapArr(base, (x) => x * 3 + 1);
    const filtered = filterArr(mapped, (x) => (x % 7) < 3);
    const reduced = reduceArr(filtered, 0, (acc, x) => (acc * 31 + x) % MOD);
    total = (total * 31 + reduced) % MOD;
}
console.log(N);
console.log(total);
