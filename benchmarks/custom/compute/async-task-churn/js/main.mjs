// async-task-churn (js entry) -- 600,000 sequential iterations, each
// creating one fresh async task that is awaited immediately.
//
// Run: node main.mjs
//
// Per iteration i (0..599999): payload is the 64-char string with
// char j = String.fromCharCode(97 + ((i + 7*j) % 26)) for j=0..63, and
// sumCodes is the sum of its char codes. One fresh async task captures
// (i, payload, sumCodes), awaits an already-resolved promise three
// times (plus one extra resolved await when i % 4096 === 0), and
// returns i + sumCodes + payload.length. The main loop awaits that
// single task at once (no retention array), folds
// total = (total + contribution) % 1000000007, and drops the task.
//
// The output is identical to the cp3, Python, Go and Java entries.

const ITER = 600000;
const MOD = 1000000007;

async function work(i, payload, sumCodes) {
  await Promise.resolve();
  await Promise.resolve();
  await Promise.resolve();
  if (i % 4096 === 0) {
    await Promise.resolve();
  }
  return i + sumCodes + payload.length;
}

let total = 0;
for (let i = 0; i < ITER; i++) {
  let payload = "";
  for (let j = 0; j < 64; j++) {
    payload += String.fromCharCode(97 + ((i + 7 * j) % 26));
  }
  let sumCodes = 0;
  for (let j = 0; j < payload.length; j++) {
    sumCodes += payload.charCodeAt(j);
  }
  const contribution = await work(i, payload, sumCodes);
  total = (total + contribution) % MOD;
}

console.log(total);
