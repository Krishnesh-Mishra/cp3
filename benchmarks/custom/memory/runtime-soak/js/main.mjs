// runtime-soak (js entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + awaited mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Run:    node main.mjs
//
// Same workload, same constants and same output in every language entry.
// State init: state[a] = (97*a + 13) % MOD, so session 0's initial
// constant is 13. Each round r, sessions run in order a = 0..1999: msg
// reads the predecessor's current state (session 0 reads its initial
// constant 13), msg = (pred + r) % MOD; after the awaited mock
// response, h = (msg*31 + a + r) % MOD; state[a] =
// (state[a]*1103515245 + 12345 + h) % MOD; acc = (acc + h) % MOD.
// After rounds 39/79/119/159 all states are written to a temp file
// (one integer per line), dropped, reloaded and unlinked. Output:
// acc, then 1 iff RSS growth < 512 MiB.
//
// Mock response: an already-resolved promise, the sequential-await
// spelling node uses in async-fanout phase 2. A sequential
// setTimeout(..., 0) per session is not viable here: measured on this
// machine, 2,000 sequential setTimeout(0) awaits took 31 s (~15 ms
// each), which extrapolates to over an hour at 320,000 ops. RSS is
// the real process.memoryUsage().rss; raw RSS is never folded, only
// the boolean. The suite's benchlib peak-RSS sampler is primary.

import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const SESSIONS = 2000;
const ROUNDS = 160;
const MOD = 1000003;
const INIT0 = 13;
const RSS_LIMIT = 512 * 1024 * 1024;

const file = path.join(os.tmpdir(), "cp3-bench-runtime-soak.txt");

function sleep0() {
  return Promise.resolve();
}

function persistAndReload(state) {
  let text = "";
  for (const value of state) {
    text += `${value}\n`;
  }
  fs.writeFileSync(file, text, "ascii");
  const loaded = fs
    .readFileSync(file, "utf8")
    .split("\n")
    .filter((line) => line.length > 0)
    .map((line) => Number(line));
  fs.unlinkSync(file);
  return loaded;
}

const rssStart = process.memoryUsage().rss;
let state = Array.from({ length: SESSIONS }, (_, a) => (97 * a + 13) % MOD);
let acc = 0;

for (let r = 0; r < ROUNDS; r++) {
  for (let a = 0; a < SESSIONS; a++) {
    const pred = a === 0 ? INIT0 : state[a - 1];
    const msg = (pred + r) % MOD;
    await sleep0(); // mock response: await an already-resolved value
    const h = (msg * 31 + a + r) % MOD;
    state[a] = (state[a] * 1103515245 + 12345 + h) % MOD;
    acc = (acc + h) % MOD;
  }
  if ((r + 1) % 40 === 0) {
    state = persistAndReload(state);
  }
}

const rssOk = process.memoryUsage().rss - rssStart < RSS_LIMIT ? 1 : 0;
console.log(acc);
console.log(rssOk);
