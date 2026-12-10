// http-client-concurrent (js entry) -- stdlib only (global fetch).
//
// Run: node main.mjs <port>   (the runner-owned mock server's port)
//
// Workload (identical in every language, see ../README.md):
//   REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
//   (launch 256, await Promise.all, next wave).  chk(N) = (N*31+7) %
//   1000003; the expected body is exactly `item-${N}-${chk(N)}`.  A
//   mismatch or any error counts as a failure.  fold = sum(chk(N) for
//   successes) % 1000000007.
//
// Output (two lines on full success):
//   <success count>
//   fold=<fold>
//   and, only when there were failures, a third line: ERR <failures>
//
// Mechanism: fetch + Promise.all waves, no custom dispatcher.

const REQUESTS = 5000;
const WAVE = 256;
const CHK_MOD = 1000003;
const FOLD_MOD = 1000000007;

const port = Number(process.argv[2] ?? 8080);
const base = `http://127.0.0.1:${port}`;

function chk(n) {
  return (n * 31 + 7) % CHK_MOD;
}

async function one(n) {
  try {
    const res = await fetch(`${base}/item?i=${n}`);
    if (!res.ok) return -1;
    const body = await res.text();
    return body === `item-${n}-${chk(n)}` ? chk(n) : -1;
  } catch {
    return -1;
  }
}

let count = 0;
let errs = 0;
let fold = 0;
for (let start = 0; start < REQUESTS; start += WAVE) {
  const end = Math.min(start + WAVE, REQUESTS);
  const promises = [];
  for (let n = start; n < end; n++) promises.push(one(n));
  const values = await Promise.all(promises);
  for (const value of values) {
    if (value >= 0) {
      count += 1;
      fold = (fold + value) % FOLD_MOD;
    } else {
      errs += 1;
    }
  }
}

console.log(count);
console.log(`fold=${fold}`);
if (errs > 0) console.log(`ERR ${errs}`);
