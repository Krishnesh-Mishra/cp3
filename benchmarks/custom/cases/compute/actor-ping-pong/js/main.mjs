// actor-ping-pong (js entry) -- two async actors exchanging messages.
//
// Run: node main.mjs
//
// Two mutable deferred slots, one per direction (toPong: ping -> pong,
// toPing: pong -> ping). The receiver of a slot installs the fresh
// deferred for the next round before the sender can send again: pong
// replaces toPong right after awaiting it and before replying, and
// ping replaces toPing right after awaiting a reply and before sending
// the next round. Strict alternation means at most one message is in
// flight, so the fresh slot is always in place when the next send
// happens. Same workload and same output as every other entry.

const ROUNDS = 750000;
const MOD = 1000000007;

let toPong = Promise.withResolvers();
let toPing = Promise.withResolvers();
let acc = 0;
let last = 0;

async function pong() {
  for (let i = 0; i < ROUNDS; i++) {
    const v = await toPong.promise;
    toPong = Promise.withResolvers();
    toPing.resolve(v + 1);
  }
}

async function ping() {
  for (let r = 0; r < ROUNDS; r++) {
    toPong.resolve(r);
    const reply = await toPing.promise;
    toPing = Promise.withResolvers();
    acc = (acc + reply) % MOD;
    last = reply;
  }
}

const pongPromise = pong();
await ping();
await pongPromise;

console.log(acc);
console.log(last);
