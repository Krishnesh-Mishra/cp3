// async-task-density (js entry) -- 80,000 async tasks suspended on one
// shared gate promise, then released all at once.
//
// Run: node main.mjs
//
// Task i builds a Payload (s=256 chars
// String.fromCharCode(97+((i+7*j)%26)) for j=0..255, sumCodes=sum of the
// char codes of s), awaits the shared gate promise with the payload, its
// index and sumCodes live in the suspended frame, then returns
// i + sumCodes + s.length. Invoking an async function runs it
// synchronously to its first await, so every task reaches the gate
// during creation. The gate (Promise.withResolvers(), created before
// any task) stays unresolved for a 1500ms hold (the hold the suite RSS
// sampler catches), is then resolved, all tasks are joined with
// Promise.all, and the contributions are folded as a commutative sum
// mod 1000000007. Output is two lines: the joined count, then the sum.
//
// The output is identical to the cp3, Python, Go and Java entries.

const FRAMES = 80000;
const MOD = 1000000007;
const HOLD_MS = 1500;

class Payload {
  constructor(i) {
    this.i = i;
    this.s = "";
    for (let j = 0; j < 256; j++) {
      this.s += String.fromCharCode(97 + ((i + 7 * j) % 26));
    }
    this.sumCodes = 0;
    for (let j = 0; j < this.s.length; j++) {
      this.sumCodes += this.s.charCodeAt(j);
    }
  }
}

async function work(i, gatePromise) {
  const payload = new Payload(i);
  await gatePromise;
  return payload.i + payload.sumCodes + payload.s.length;
}

const gate = Promise.withResolvers();
const promises = Array.from({ length: FRAMES }, (_, i) => work(i, gate.promise));

await new Promise((resolve) => setTimeout(resolve, HOLD_MS));
gate.resolve(0);

const values = await Promise.all(promises);

let total = 0;
for (const value of values) {
  total = (total + value) % MOD;
}

console.log(values.length);
console.log(total);
