// async-cancellation (js entry) -- 50,000 async tasks; every even task is
// aborted after all tasks have started, and every task runs its cleanup.
//
// Run: node main.mjs
//
// Task n waits BASE_DELAY_MS + (n % 20) ms, then adds n to fired_sum. The
// main body launches all 50,000 tasks, yields once (so every task has
// started and registered its wait), then aborts every even n. A task whose
// wait is aborted counts `cancelled`; every task counts `finally` on the
// way out. Identical constants, task structure and output in every entry;
// see ../README.md.

const N = 50000;
const BASE_DELAY_MS = 500;

let firedSum = 0;
let cancelled = 0;
let finallyCount = 0;

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function abortPromise(signal) {
  return new Promise((resolve, reject) => {
    signal.addEventListener("abort", () => {
      reject(new Error("AbortError"));
    }, { once: true });
  });
}

async function run(n, signal) {
  try {
    await Promise.race([sleep(BASE_DELAY_MS + (n % 20)), abortPromise(signal)]);
    firedSum += n;
  } catch (e) {
    cancelled += 1;
  } finally {
    finallyCount += 1;
  }
}

const controllers = [];
const promises = [];
for (let n = 0; n < N; n++) {
  const controller = new AbortController();
  controllers.push(controller);
  promises.push(run(n, controller.signal));
}

// Yield once: invoking an async function runs it synchronously to its first
// await, so every task has started and registered its timer by now.
await Promise.resolve();

for (let n = 0; n < N; n += 2) {
  controllers[n].abort();
}

await Promise.all(promises);

console.log(`fired_sum=${firedSum}`);
console.log(`cancelled=${cancelled}`);
console.log(`finally=${finallyCount}`);
