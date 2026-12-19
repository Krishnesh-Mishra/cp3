// json-stream-incremental (js entry) -- feed a 7,804,373-byte JSON array
// text to a hand-written incremental scanner in 64-byte fragments, extract
// each record object when its closing brace completes, parse that single
// record with JSON.parse, and fold its fields.
//
// Run: node main.mjs
//
// Expected output: 647211,120000 (see the task README). The scanner state
// transitions are the shared pseudocode in the README; only the single-record
// field extraction uses a stdlib JSON parser.

const RECORDS = 120000;
const FRAG = 64;
const MOD = 1000003;

const parts = new Array(RECORDS);
for (let n = 0; n < RECORDS; n++) {
  parts[n] =
    `{"id":${n},"score":${(n * 29) % 100000},"name":"item-${n}","tags":["a","bb"]}`;
}
const text = "[" + parts.join(",") + "]";

let depth = 0;
let inStr = false;
let esc = false;
let inRec = false;
let rec = "";
let h = 0;
let count = 0;

for (let off = 0; off < text.length; off += FRAG) {
  const chunk = text.slice(off, off + FRAG);
  for (let j = 0; j < chunk.length; j++) {
    const c = chunk[j];
    if (inRec) {
      rec += c;
    }
    if (inStr) {
      if (esc) {
        esc = false;
      } else if (c === "\\") {
        esc = true;
      } else if (c === '"') {
        inStr = false;
      }
    } else {
      if (c === '"') {
        inStr = true;
        esc = false;
      } else if (c === "{") {
        if (depth === 1 && !inRec) {
          inRec = true;
          rec = c;
        }
        depth += 1;
      } else if (c === "[") {
        depth += 1;
      } else if (c === "}") {
        depth -= 1;
        if (inRec && depth === 1) {
          const record = JSON.parse(rec);
          let tagSum = 0;
          for (const tag of record.tags) {
            tagSum += tag.length;
          }
          h = (h * 31 + record.id + record.score + record.name.length + tagSum) % MOD;
          count += 1;
          inRec = false;
          rec = "";
        }
      } else if (c === "]") {
        depth -= 1;
      }
    }
  }
}

console.log(`${h},${count}`);
