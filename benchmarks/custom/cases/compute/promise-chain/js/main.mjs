// promise-chain (js entry) -- a 2,000,000-link .then() chain.
//
// Run: node main.mjs
//
// Start from a resolved promise; every link's continuation takes the
// previous value v, counts one side-effect increment, and returns v + 1.
// .then() is called CHAIN times in one synchronous loop, building the whole
// chain of pending promises before any continuation runs; the microtask
// queue then drains the chain link by link, and awaiting the tail yields
// the final value.
//
// The output is identical to every other language entry (see ../README.md).

const CHAIN = 2000000;

let side = 0;

let p = Promise.resolve(0);
for (let i = 0; i < CHAIN; i++) {
  p = p.then((v) => {
    side += 1;
    return v + 1;
  });
}

const result = await p;

console.log(`final=${result}`);
console.log(`side=${side}`);
