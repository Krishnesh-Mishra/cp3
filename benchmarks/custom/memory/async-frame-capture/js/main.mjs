// async-frame-capture (js entry) -- 80,000 concurrent async tasks, each
// retaining a payload object across two await points.
//
// Run: node main.mjs
//
// Task i builds a Payload (a=i, b=(i*31)%1000, arr=[i..i+15],
// s=32 chars String.fromCharCode(97+((i+7*j)%26))), awaits a zero-delay
// timer twice with the payload live in the async frame, then returns
// a+b+sum(arr)+sum(char codes of s). All tasks are created first, joined
// with Promise.all, and folded by index: total=(total*31+v)%1000003.
//
// The output is identical to the cp3, Python, Go and Java entries.

const FRAMES = 80000;
const MOD = 1000003;

class Payload {
  constructor(i) {
    this.a = i;
    this.b = (i * 31) % 1000;
    this.arr = [];
    for (let k = 0; k < 16; k++) this.arr.push(i + k);
    this.s = "";
    for (let j = 0; j < 32; j++) {
      this.s += String.fromCharCode(97 + ((i + 7 * j) % 26));
    }
  }
}

function sleep0() {
  return new Promise((resolve) => setTimeout(resolve, 0));
}

async function work(i) {
  const payload = new Payload(i);
  await sleep0();
  await sleep0();
  let total = payload.a + payload.b;
  for (const v of payload.arr) total += v;
  for (let j = 0; j < payload.s.length; j++) total += payload.s.charCodeAt(j);
  return total;
}

const values = await Promise.all(
  Array.from({ length: FRAMES }, (_, i) => work(i)),
);

let folded = 0;
for (const value of values) {
  folded = (folded * 31 + value) % MOD;
}

console.log(folded);
