// dag-scheduler (js entry) -- Kahn wavefront scheduling over a DAG.
//
// Run: node main.mjs
//
// TASKS tasks indexed 0..TASKS-1. Task i depends on the deduplicated set
// {i-1, floor(i/2), (31*i+17)%i} (i=0: none). The scheduler repeatedly
// takes the ready wave (unresolved-dependency count 0, not yet run),
// executes the wave concurrently with Promise.all, then decrements each
// finished task's dependents' counts. Task i computes
// val[i] = (i+1) + sum(val[dep]) modulo MOD. After all waves, fold BY
// INDEX: total = sum(val[i]) % MOD and xor_fold = val[0] ^ val[1] ^ ... .
//
// Identical constants, generation, waves, formula and output (two lines:
// total, then xor_fold) in every language entry; see ../README.md.

const TASKS = 250000;
const MOD = 1000000007;

function depsOf(i) {
  if (i === 0) return [];
  const out = [];
  for (const d of [i - 1, Math.floor(i / 2), (31 * i + 17) % i]) {
    if (!out.includes(d)) out.push(d);
  }
  return out;
}

const deps = Array.from({ length: TASKS }, (_, i) => depsOf(i));
const dependents = Array.from({ length: TASKS }, () => []);
const remaining = new Array(TASKS).fill(0);
for (let i = 0; i < TASKS; i++) {
  remaining[i] = deps[i].length;
  for (const d of deps[i]) dependents[d].push(i);
}

const val = new Array(TASKS).fill(0);

async function run(i) {
  // Yield once so every task in the wave is created before any of them
  // computes; the Promise.all below is the wave barrier.
  await Promise.resolve();
  let total = i + 1;
  for (const d of deps[i]) total += val[d];
  val[i] = total % MOD;
}

let ready = [];
for (let i = 0; i < TASKS; i++) {
  if (remaining[i] === 0) ready.push(i);
}

while (ready.length > 0) {
  const wave = ready;
  await Promise.all(wave.map((i) => run(i)));
  const nxt = [];
  for (const u of wave) {
    for (const w of dependents[u]) {
      remaining[w] -= 1;
      if (remaining[w] === 0) nxt.push(w);
    }
  }
  ready = nxt;
}

let total = 0;
let xorFold = 0;
for (let i = 0; i < TASKS; i++) {
  total = (total + val[i]) % MOD;
  xorFold ^= val[i];
}
console.log(total);
console.log(xorFold);
