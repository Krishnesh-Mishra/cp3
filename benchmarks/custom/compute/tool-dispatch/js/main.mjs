// tool-dispatch (js entry) -- 1,000 named tools in a string-keyed map,
// 600,000 LCG-driven calls, hand-built serialization and byte fold.
//
// Run: node main.mjs
//
// Same workload and output in every language entry (README has the
// table/formulas/LCG/expected values). Map: JS Map; factory makeTool(i)
// returns a closure capturing kind/p/q (const per factory call).

const MOD = 1000003;

function makeTool(i) {
  const kind = i % 8;
  const p = i % 97;
  const q = i % 53;
  return (x) => {
    let r;
    if (kind === 0) r = x + p;
    else if (kind === 1) r = x * p + q;
    else if (kind === 2) r = x + q * 31;
    else if (kind === 3) r = x * x + p;
    else if (kind === 4) r = x * 3 + q;
    else if (kind === 5) r = x - p + MOD;
    else if (kind === 6) r = x + q * q;
    else r = (x + p) * (q + 1);
    return r % MOD;
  };
}

const tools = new Map();
for (let i = 0; i < 1000; i++) {
  tools.set("tool_" + i, makeTool(i));
}

let state = 123456789;
function next() {
  state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
  return state;
}

let success = 0;
let fail = 0;
let h = 0;
for (let call = 0; call < 600000; call++) {
  const idx = next() % 1000;
  const arg = next() % 100000;
  const valid = next() % 100;
  let name;
  if (valid < 5) {
    const bad = 1000 + (next() % 500);
    name = "tool_" + bad;
    tools.get(name);
    fail++;
    continue;
  }
  name = "tool_" + idx;
  const tool = tools.get(name);
  const r = tool(arg);
  const s = '{"t":"' + name + '","r":' + r + '}';
  for (let j = 0; j < s.length; j++) {
    h = (h * 31 + s.charCodeAt(j)) % MOD;
  }
  success++;
}

console.log(success);
console.log(fail);
console.log(h);
