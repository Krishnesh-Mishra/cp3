// refcount-churn (js entry) -- ZERO allocation inside the hot loop: 1024
// preallocated objects and a 4096-slot ring of object references;
// 8,000,000 iterations of LCG pick -> 3-deep identity pass -> ring store
// (overwriting drops the previous reference) -> fold read. JS references
// are traced by the GC, not reference-counted: the pass/store/drop here is
// a reference copy inside a generational/precise tracing collector, which
// is exactly the honest contrast with the Rc/shared_ptr entries. One
// checksum at the end.
//
// Run: node main.mjs
//
// Same workload and same output in every language entry (expected value in
// the task README). The pool and ring are fully preallocated; the loop body
// creates no objects, arrays or collections in any entry. Every
// intermediate stays below 2^53 so the arithmetic is exact.

class Obj {
  constructor(id, val) {
    this.id = id;
    this.val = val;
  }
}

function f1(o) { return o; }
function f2(o) { return o; }
function f3(o) { return o; }

const POOL = 1024;
const RING = 4096;
const ITER = 8000000;
const MOD = 1000000007;

const pool = [];
for (let i = 0; i < POOL; i++) {
  pool.push(new Obj(i, (i * 1103515245 + 12345) % 1000003));
}
const ring = new Array(RING).fill(null);

let state = 123456789;
let total = 0;
for (let iter = 0; iter < ITER; iter++) {
  state ^= state << 13;
  state >>>= 0;
  state ^= state >>> 17;
  state >>>= 0;
  state ^= state << 5;
  state >>>= 0;
  const obj = f3(f2(f1(pool[state % 1024])));
  ring[iter % RING] = obj;
  total = (total + obj.val) % MOD;
  if (iter % 1024 === 0) {
    let temp = obj;
    temp = null;
  }
}
console.log(total);
