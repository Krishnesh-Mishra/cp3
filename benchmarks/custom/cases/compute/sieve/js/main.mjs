const N = 5_000_000;
const MOD = 65521;

const is_composite = new Int32Array(N + 1);
is_composite[0] = 1;
is_composite[1] = 1;
// Odd-only marking below never touches even numbers, so every even
// number from 4 up is composite and is marked up front.
for (let i = 4; i <= N; i += 2) {
    is_composite[i] = 1;
}
for (let i = 3; i * i <= N; i += 2) {
    if (is_composite[i] === 0) {
        for (let j = i * i; j <= N; j += 2 * i) {
            is_composite[j] = 1;
        }
    }
}
let pi = 0;
for (let i = 2; i <= N; ++i) {
    if (is_composite[i] === 0) {
        ++pi;
    }
}
let total = 0;
for (let i = 2; i <= N; ++i) {
    if (is_composite[i] === 0) {
        total = (total * 31 + (i % MOD)) % MOD;
    }
}
console.log(pi);
console.log(total);
