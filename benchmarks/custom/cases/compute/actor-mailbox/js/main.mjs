// actor-mailbox (js entry) -- hand-rolled per-actor queues, simulated
// sequentially in one async function (no stdlib actor primitive is used).
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5; JS bitwise
// ops are signed 32-bit, so state is normalised with >>> 0 each step
// to hold the unsigned 32-bit value -- the bit pattern is identical
// in every language) and enqueues value (msg * 31 + 7) % 10007 on
// that actor if its queue length (array length minus head index) is
// below CAP, else counts an overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum, awaiting a zero-delay timer (sleep 0) between passes.
//
// Same workload and same output as every other language entry (see
// the task README).

const ACTORS = 2000;
const CAP = 128;
const MSGS = 3000000;
const DRAIN_PER_PASS = 64;

const queues = Array.from({ length: ACTORS }, () => []);
const heads = new Array(ACTORS).fill(0);

let state = 2654435769 >>> 0;
function next() {
  state ^= state << 13;
  state ^= state >>> 17;
  state ^= state << 5;
  state >>>= 0;
  return state;
}

let overflow = 0;
for (let msg = 0; msg < MSGS; msg++) {
  const target = next() % ACTORS;
  const value = (msg * 31 + 7) % 10007;
  if (queues[target].length - heads[target] < CAP) {
    queues[target].push(value);
  } else {
    overflow = overflow + 1;
  }
}

let drained = 0;
let sum = 0;
while (true) {
  let drainedThisPass = 0;
  for (let actor = 0; actor < ACTORS; actor++) {
    let taken = 0;
    while (taken < DRAIN_PER_PASS && heads[actor] < queues[actor].length) {
      sum = sum + queues[actor][heads[actor]];
      heads[actor] = heads[actor] + 1;
      drained = drained + 1;
      drainedThisPass = drainedThisPass + 1;
      taken = taken + 1;
    }
  }
  if (drainedThisPass === 0) break;
  await new Promise((resolve) => setTimeout(resolve, 0));
}

console.log(drained);
console.log(sum);
console.log(overflow);
