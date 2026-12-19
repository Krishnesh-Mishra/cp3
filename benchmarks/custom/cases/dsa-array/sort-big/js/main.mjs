const INT_N = 1000000;
const STRING_N = 100000;
const OBJECT_N = 200000;
const STRING_LEN = 8;
const MOD = 65521;
const MASK = (1n << 64n) - 1n;

class Item {
    constructor(key, tag) {
        this.key = key;
        this.tag = tag;
    }
}

function xsNext(x) {
    let y = x;
    y = y ^ ((y << 13n) & MASK);
    y = y ^ (y >> 7n);
    y = y ^ ((y << 17n) & MASK);
    return y & MASK;
}

function compareStr(a, b) {
    let n = a.length;
    if (b.length < n) n = b.length;
    for (let i = 0; i < n; ++i) {
        const ca = a.charCodeAt(i);
        const cb = b.charCodeAt(i);
        if (ca !== cb) return ca < cb ? -1 : 1;
    }
    if (a.length < b.length) return -1;
    if (a.length > b.length) return 1;
    return 0;
}

function sortInts(a, aux) {
    const n = a.length;
    let width = 1;
    while (width < n) {
        for (let lo = 0; lo < n; lo += 2 * width) {
            let mid = lo + width;
            if (mid > n) mid = n;
            let hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                let i = lo;
                let j = mid;
                let k = lo;
                while (i < mid && j < hi) {
                    if (a[i] <= a[j]) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (let p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

function sortStrings(a, aux) {
    const n = a.length;
    let width = 1;
    while (width < n) {
        for (let lo = 0; lo < n; lo += 2 * width) {
            let mid = lo + width;
            if (mid > n) mid = n;
            let hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                let i = lo;
                let j = mid;
                let k = lo;
                while (i < mid && j < hi) {
                    if (compareStr(a[i], a[j]) <= 0) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (let p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

function sortItems(a, aux) {
    const n = a.length;
    let width = 1;
    while (width < n) {
        for (let lo = 0; lo < n; lo += 2 * width) {
            let mid = lo + width;
            if (mid > n) mid = n;
            let hi = lo + 2 * width;
            if (hi > n) hi = n;
            if (mid < hi) {
                let i = lo;
                let j = mid;
                let k = lo;
                while (i < mid && j < hi) {
                    if (a[i].key <= a[j].key) {
                        aux[k] = a[i];
                        ++i;
                    } else {
                        aux[k] = a[j];
                        ++j;
                    }
                    ++k;
                }
                while (i < mid) {
                    aux[k] = a[i];
                    ++i;
                    ++k;
                }
                while (j < hi) {
                    aux[k] = a[j];
                    ++j;
                    ++k;
                }
                for (let p = lo; p < hi; ++p) a[p] = aux[p];
            }
        }
        width *= 2;
    }
}

let r = 12345n;
let total = 0;

const ints = new Int32Array(INT_N);
for (let i = 0; i < INT_N; ++i) {
    r = xsNext(r);
    ints[i] = Number(r % 1000000n);
}
sortInts(ints, new Int32Array(INT_N));
for (const v of ints) total = (total * 31 + (v % MOD)) % MOD;

const strings = new Array(STRING_N);
for (let i = 0; i < STRING_N; ++i) {
    let s = "";
    for (let j = 0; j < STRING_LEN; ++j) {
        r = xsNext(r);
        s += String.fromCharCode(97 + Number(r % 26n));
    }
    strings[i] = s;
}
sortStrings(strings, new Array(STRING_N));
for (const s of strings) {
    for (let j = 0; j < s.length; ++j) {
        total = (total * 31 + s.charCodeAt(j)) % MOD;
    }
}

const items = new Array(OBJECT_N);
for (let i = 0; i < OBJECT_N; ++i) {
    r = xsNext(r);
    items[i] = new Item(Number(r % 100000n), i);
}
sortItems(items, new Array(OBJECT_N));
for (const item of items) total = (total * 31 + (item.tag % MOD)) % MOD;

console.log(INT_N);
console.log(total);
