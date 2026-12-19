// zero-copy-buffer-slice (js entry) -- 5,000,000 Buffer.subarray views of
// length 128 over one 8 MiB buffer; fold first/middle/last byte of each view.
//
// Run:    node main.mjs
//
// The view mechanism is Buffer.subarray: the view shares the parent buffer's
// memory (zero-copy pointer+length). The contrast case (dsa-array/buffer-copy)
// uses Buffer.concat to build a fresh owning buffer per iteration; this case
// creates only views and reads three bytes.

const BIG = 8388608; // 8 MiB
const VIEWS = 5000000;
const VIEW_LEN = 128;
const MOD = 1000000007;

const buf = Buffer.alloc(BIG);
for (let i = 0; i < BIG; i++) {
  buf[i] = 32 + ((i * 31) % 95);
}

let state = 123456789;
let total = 0;
for (let v = 0; v < VIEWS; v++) {
  state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
  const offset = state % (BIG - VIEW_LEN + 1);
  const view = buf.subarray(offset, offset + VIEW_LEN);
  const n = view.length;
  total = (total + view[0] + view[n >> 1] + view[n - 1]) % MOD;
}

console.log(VIEWS);
console.log(total);
