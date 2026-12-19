// recursive-task-spawn (js entry) -- recursive async task tree.
//
// Run: node main.mjs
//
// Tree (identical in every entry): FANOUT=3, DEPTH=10 (levels 0..10,
// 88573 nodes). Root is node(0, 0); the children of node(depth, index)
// are node(depth+1, index*FANOUT + k + 1) for k = 0, 1, 2.
//
// node(depth, index):
//   await sleep(0)                 // timer yield, before anything else
//   if (cancelled) return 0;       // cooperative token, checked at the yield
//   own = (index * 31 + depth) % MOD;
//   if (depth == DEPTH) return own;
//   spawn FANOUT child tasks concurrently, await Promise.all(tasks)
//   return (own + sum(children)) % MOD;
//
// Phase A runs with the token clear. Phase B sets the token before the
// root task starts, so the root alone visits the checkpoint, returns 0
// and spawns nothing. Output is identical in every entry; see
// ../README.md.

const FANOUT = 3;
const DEPTH = 10;
const MOD = 1000000007;

let cancelled = false;

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

async function node(depth, index) {
  await sleep(0);
  if (cancelled) {
    return 0;
  }
  const own = (index * 31 + depth) % MOD;
  if (depth >= DEPTH) {
    return own;
  }
  const tasks = [];
  for (let k = 0; k < FANOUT; k++) {
    tasks.push(node(depth + 1, index * FANOUT + k + 1));
  }
  const values = await Promise.all(tasks);
  let sum = own;
  for (const value of values) {
    sum = (sum + value) % MOD;
  }
  return sum;
}

const phaseA = await node(0, 0);
cancelled = true;
const phaseB = await node(0, 0);

console.log(`phaseA=${phaseA}`);
console.log(`phaseB=${phaseB}`);
