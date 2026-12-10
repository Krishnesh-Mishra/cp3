// timer-density (js entry) -- register 200,000 timers, cancel every third
// one immediately, then drain until every surviving timer has fired and
// print how many fired and the sum of their indices.
//
// Run: node main.mjs
//
// Timer n (0-based) gets delay 300 + ((n * 7919) % 200) ms, i.e. 300-499 ms,
// so the immediate clearTimeout in the same loop iteration always wins the
// race against firing. Identical constants, cancel rule and output line in
// every language entry; see ../README.md.

const N = 200000;

let fired = 0;
let sum = 0;
let pending = 0;

let resolveDrained;
const drained = new Promise((resolve) => {
  resolveDrained = resolve;
});

// Registration is one synchronous loop: no callback can run until it yields
// at the await below, so `pending` is already final when the first timer
// fires and the last surviving callback resolves the drain promise.
for (let n = 0; n < N; n++) {
  const delay = 300 + ((n * 7919) % 200);
  const id = setTimeout(() => {
    fired += 1;
    sum += n;
    if (fired === pending) {
      resolveDrained();
    }
  }, delay);
  if (n % 3 === 0) {
    clearTimeout(id);
  } else {
    pending += 1;
  }
}

await drained;

console.log(`fired=${fired} sum=${sum}`);
