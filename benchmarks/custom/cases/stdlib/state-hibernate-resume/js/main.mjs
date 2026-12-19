// state-hibernate-resume (js entry) -- 40,000 state records hibernate to an
// NDJSON tmpfile and resume, 3 cycles.
//
// Run:    node main.mjs
//
// Same workload, same constants and same output as every other entry. Records
// are plain objects {id, state, hist[24], pending[6]}. Each cycle stringifies
// every record to one compact JSON line, writes the whole file to the fixed
// working-directory file state-hibernate.tmp, drops the in-memory array,
// reads the file back, JSON.parses each line, and advances
// state = (state * 31 + sum(hist) + pending.length) % 1000000007.
// The file is unlinked after each cycle. Prints one integer: the sum of all
// states modulo 1000000007 after 3 cycles.

import fs from "node:fs";

const RECORDS = 40000;
const HIST_N = 24;
const PEND_N = 6;
const CYCLES = 3;
const MOD = 1000000007;
const FILE = "state-hibernate.tmp";

function generate() {
  const records = [];
  for (let i = 0; i < RECORDS; i++) {
    const hist = [];
    for (let j = 0; j < HIST_N; j++) {
      hist.push(((i + 1) * (j + 3) + 17 * j + 5) % 100);
    }
    const pending = [];
    for (let k = 0; k < PEND_N; k++) {
      pending.push(((i + 1) * (k + 7) + 29 * k + 3) % 50);
    }
    records.push({
      id: i,
      state: (i * 31 + 7) % MOD,
      hist: hist,
      pending: pending,
    });
  }
  return records;
}

let records = generate();
for (let cycle = 0; cycle < CYCLES; cycle++) {
  let text = "";
  for (const rec of records) {
    text +=
      JSON.stringify({
        id: rec.id,
        state: rec.state,
        hist: rec.hist,
        pending: rec.pending,
      }) + "\n";
  }
  fs.writeFileSync(FILE, text);
  const read = fs.readFileSync(FILE, "utf8");
  const lines = read.split("\n");
  const next = [];
  for (const line of lines) {
    if (line.length === 0) {
      continue;
    }
    const rec = JSON.parse(line);
    let sumHist = 0;
    for (const v of rec.hist) {
      sumHist += v;
    }
    rec.state = (rec.state * 31 + sumHist + rec.pending.length) % MOD;
    next.push(rec);
  }
  fs.unlinkSync(FILE);
  records = next;
}

let total = 0;
for (const rec of records) {
  total = (total + rec.state) % MOD;
}
console.log(total);
