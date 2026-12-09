const N = 11;
const MOD = 65521;

const perm = new Int32Array(N);
for (let i = 0; i < N; ++i) {
    perm[i] = i + 1;
}
const temp = new Int32Array(N);
const count = new Int32Array(N + 1);
for (let m = 1; m <= N; ++m) {
    count[m] = m;
}
let fact = 1;
for (let i = 2; i <= N; ++i) {
    fact *= i;
}
let max_flips = 0;
let total = 0;
for (let p = 0; p < fact; ++p) {
    for (let i = 0; i < N; ++i) {
        temp[i] = perm[i];
    }
    let flips = 0;
    while (temp[0] !== 1) {
        const k = temp[0];
        let lo = 0;
        let hi = k - 1;
        while (lo < hi) {
            const t = temp[lo];
            temp[lo] = temp[hi];
            temp[hi] = t;
            ++lo;
            --hi;
        }
        ++flips;
    }
    if (flips > max_flips) {
        max_flips = flips;
    }
    if (p % 2 === 0) {
        total = (total * 31 + flips) % MOD;
    } else {
        total = ((total * 31 - flips) % MOD + MOD) % MOD;
    }
    if (p + 1 < fact) {
        let m = 2;
        while (m <= N) {
            const first = perm[0];
            for (let j = 0; j < m - 1; ++j) {
                perm[j] = perm[j + 1];
            }
            perm[m - 1] = first;
            if (count[m] > 1) {
                count[m]--;
                break;
            }
            count[m] = m;
            ++m;
        }
    }
}
console.log(max_flips);
console.log(total);
