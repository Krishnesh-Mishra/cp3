// matrix (js entry) -- naive i-j-k matrix multiply and transpose.
// Flat BigInt64Array arrays in row-major order (index i * N + j); indexes are
// numbers, values and the fold total are BigInt.

const N = 128;
const NN = N * N;
const MOD = 65521n;

const a = new BigInt64Array(NN);
const b = new BigInt64Array(NN);
const c = new BigInt64Array(NN);
const ct = new BigInt64Array(NN);

for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) {
    a[i * N + j] = BigInt(((i * 31 + j * 7 + 3) % 10007) - 5000);
    b[i * N + j] = BigInt(((i * 17 + j * 13 + 11) % 10007) - 5000);
  }
}

for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) {
    for (let k = 0; k < N; k++) {
      c[i * N + j] += a[i * N + k] * b[k * N + j];
    }
  }
}

let total = 0n;
for (let idx = 0; idx < NN; idx++) {
  const v = ((c[idx] % MOD) + MOD) % MOD;
  total = (total * 31n + v) % MOD;
}

for (let i = 0; i < N; i++) {
  for (let j = 0; j < N; j++) {
    ct[j * N + i] = c[i * N + j];
  }
}

for (let idx = 0; idx < NN; idx++) {
  const v = ((ct[idx] % MOD) + MOD) % MOD;
  total = (total * 31n + v) % MOD;
}

console.log(N);
console.log(total.toString());
