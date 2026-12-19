// spectral-norm (js entry) -- power iteration for the largest singular value.
// Flat Float64Array arrays; A(i, j) is evaluated on the fly in the inner loops.

const N = 400;
const ITERS = 10;
const MOD = 65521;

function A(i, j) {
  const den = ((i + j) * (i + j + 1)) / 2 + i + 1;
  return 1.0 / den;
}

const u = new Float64Array(N).fill(1.0);
const v = new Float64Array(N);

for (let it = 0; it < ITERS; it++) {
  for (let i = 0; i < N; i++) {
    let s = 0.0;
    for (let j = 0; j < N; j++) {
      s += A(j, i) * u[j];
    }
    v[i] = s;
  }
  for (let i = 0; i < N; i++) {
    let s = 0.0;
    for (let j = 0; j < N; j++) {
      s += A(i, j) * v[j];
    }
    u[i] = s;
  }
}

let ss = 0.0;
for (let i = 0; i < N; i++) {
  ss += u[i] * u[i];
}
const norm = Math.sqrt(ss);

let total = 0;
const q = Math.trunc(norm * 1e12);
total = (total * 31 + (q % MOD)) % MOD;
for (let i = 0; i < N; i++) {
  const t = Math.trunc(Math.abs(u[i]) * 1e9) % MOD;
  total = (total * 31 + t) % MOD;
}

console.log(N);
console.log(total);
