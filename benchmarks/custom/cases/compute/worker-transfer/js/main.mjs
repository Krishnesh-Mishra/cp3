// worker-transfer (js entry) -- 4 persistent worker_threads in worker.mjs.
//
// Run: node main.mjs
//
// Pool created once; 800 rounds, one request per worker per round
// (3200 transfers). Each round issues all 4 requests before awaiting
// any reply, then folds replies in worker order (see README).
import { Worker } from "node:worker_threads";

const WORKERS = 4;
const ROUNDS = 800;
const MOD = 1000003;

function makeMsg(t) {
  const kind = t % 3;
  if (kind === 1) {
    const values = Array.from({ length: 1024 }, (_, i) => (i * 37 + t * 101) % 10007);
    return { id: t, kind, text: "", inner: { values } };
  }
  const n = kind === 0 ? 65536 : 32768;
  let text = "";
  for (let i = 0; i < n; i++) {
    text += String.fromCharCode(
      kind === 0 ? 97 + ((i * 7 + t * 13) % 26) : 33 + ((i * 31 + t * 17) % 94));
  }
  return { id: t, kind, text, inner: { values: [] } };
}

function fold(reply, total) {
  total = (total * 31 + reply.kind) % MOD;
  let length, first, last, s;
  if (reply.kind === 1) {
    const seq = reply.inner.values;
    length = seq.length;
    first = seq[0];
    last = seq[length - 1];
    s = 0;
    for (const v of seq) s += v;
  } else {
    const text = reply.text;
    length = text.length;
    first = text.charCodeAt(0);
    last = text.charCodeAt(length - 1);
    s = 0;
    for (let i = 0; i < length; i++) s += text.charCodeAt(i);
  }
  total = (total * 31 + length) % MOD;
  total = (total * 31 + first) % MOD;
  total = (total * 31 + last) % MOD;
  total = (total * 31 + (s % MOD)) % MOD;
  return total;
}

function request(worker, msg) {
  return new Promise((resolve, reject) => {
    const onMessage = (m) => { cleanup(); resolve(m); };
    const onError = (e) => { cleanup(); reject(e); };
    const cleanup = () => {
      worker.off("message", onMessage);
      worker.off("error", onError);
    };
    worker.on("message", onMessage);
    worker.on("error", onError);
    worker.postMessage(msg);
  });
}

const workers = [];
for (let w = 0; w < WORKERS; w++) {
  workers.push(new Worker(new URL("./worker.mjs", import.meta.url)));
}

let total = 0;
try {
  for (let round = 0; round < ROUNDS; round++) {
    const pending = workers.map((worker, w) => request(worker, makeMsg(round * WORKERS + w)));
    for (const p of pending) {
      total = fold(await p, total);
    }
  }
} finally {
  await Promise.all(workers.map((worker) => worker.terminate()));
}

console.log(ROUNDS * WORKERS);
console.log(total);
