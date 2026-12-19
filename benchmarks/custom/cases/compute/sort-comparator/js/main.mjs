const N = 200_000;
const MOD = 65_521;
const MASK64 = 0xFFFFFFFFFFFFFFFFn;

function xs_next(x) {
    let y = x;
    y ^= (y << 13n) & MASK64;
    y ^= y >> 7n;
    y ^= (y << 17n) & MASK64;
    return y & MASK64;
}

function generate() {
    const arr = new Int32Array(N);
    let r = 12345n;
    for (let i = 0; i < N; ++i) {
        r = xs_next(r);
        arr[i] = Number(r % 1000000n);
    }
    return arr;
}

function sortRange(arr, tmp, lo, hi, cmp) {
    if (hi - lo <= 1) return;
    const mid = (lo + hi) / 2 | 0;
    sortRange(arr, tmp, lo, mid, cmp);
    sortRange(arr, tmp, mid, hi, cmp);
    let i = lo;
    let j = mid;
    let k = lo;
    while (i < mid && j < hi) {
        if (cmp(arr[i], arr[j])) {
            tmp[k] = arr[i];
            ++i;
        } else {
            tmp[k] = arr[j];
            ++j;
        }
        ++k;
    }
    while (i < mid) {
        tmp[k] = arr[i];
        ++i;
        ++k;
    }
    while (j < hi) {
        tmp[k] = arr[j];
        ++j;
        ++k;
    }
    let p = lo;
    while (p < hi) {
        arr[p] = tmp[p];
        ++p;
    }
}

function sortWithComparator(arr, cmp) {
    const tmp = new Int32Array(N);
    sortRange(arr, tmp, 0, N, cmp);
}

function fold(arr, total) {
    for (let i = 0; i < N; ++i) {
        total = (total * 31 + arr[i]) % MOD;
    }
    return total;
}

let total = 0;
let arr = generate();
sortWithComparator(arr, (a, b) => a < b);
total = fold(arr, total);
arr = generate();
sortWithComparator(arr, (a, b) => a > b);
total = fold(arr, total);
console.log(N);
console.log(total);
