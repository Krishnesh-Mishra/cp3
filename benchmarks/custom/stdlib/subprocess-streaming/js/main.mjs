// subprocess-streaming (js entry) -- 96 concurrent-batch child processes.
//
// Run: node main.mjs
//
// Same workload, tokens, batching, fold definitions and output line in every
// language entry (see ../README.md).
//
// Mechanism: node:child_process spawn. All 16 children of a batch are spawned
// in one synchronous loop (no I/O callback can run until it yields, so no
// chunk can be missed), their stdout/stderr 'data' events fold bytes as they
// arrive, and the batch joins on each child's 'close' event (after stdio EOF,
// unlike 'exit'). Windows suite machine: token children are spelled through
// cmd /c; the sleeper is the ping executable spawned directly, for the orphan
// reason documented in ../README.md.

import { spawn } from "node:child_process";

const BATCHES = 6;
const BATCH = 16;

let stdoutBytes = 0;
let stderrBytes = 0;
let byteFold = 0;
let exit3Count = 0;

function delay(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function foldChunk(chunk, isStderr) {
  if (isStderr) {
    stderrBytes += chunk.length;
  } else {
    stdoutBytes += chunk.length;
  }
  for (const byte of chunk) {
    if (byte !== 13 && byte !== 10) { // CR/LF terminator is not a token byte
      byteFold += byte;
    }
  }
}

async function runBatch(batch) {
  const running = [];
  try {
    for (let i = 0; i < BATCH; i++) {
      const g = batch * BATCH + i;
      const script = g % 2 === 0 ? `echo tok${g}` : `echo tok${g}>&2&exit 3`;
      const child = spawn("cmd", ["/c", script], {
        stdio: ["ignore", "pipe", "pipe"],
        windowsHide: true,
      });
      child.stdout.on("data", (chunk) => foldChunk(chunk, false));
      child.stderr.on("data", (chunk) => foldChunk(chunk, true));
      const closed = new Promise((resolve, reject) => {
        child.on("error", reject);
        child.on("close", (code) => resolve(code));
      });
      running.push({ child, closed });
    }
  } catch (err) {
    for (const { child } of running) child.kill();
    await Promise.allSettled(running.map(({ closed }) => closed));
    throw err;
  }

  let codes;
  try {
    codes = await Promise.all(running.map(({ closed }) => closed));
  } catch (err) {
    for (const { child } of running) child.kill();
    await Promise.allSettled(running.map(({ closed }) => closed));
    throw err;
  }
  for (const code of codes) {
    if (code === 3) exit3Count += 1;
  }
}

for (let batch = 0; batch < BATCHES; batch++) {
  await runBatch(batch);
}

const sleeper = spawn("ping", ["-n", "30", "127.0.0.1"], {
  stdio: "ignore",
  windowsHide: true,
});
const sleeperClosed = new Promise((resolve, reject) => {
  sleeper.on("error", reject);
  sleeper.on("close", (code) => resolve(code));
});
let sleeperCode;
try {
  await delay(50);
  sleeper.kill();
} finally {
  sleeperCode = await sleeperClosed;
}
const killedNonzero = sleeperCode !== 0 ? 1 : 0;

console.log(
  `stdout_bytes=${stdoutBytes} stderr_bytes=${stderrBytes} ` +
  `byte_fold=${byteFold} exit3_count=${exit3Count} killed_nonzero=${killedNonzero}`,
);
