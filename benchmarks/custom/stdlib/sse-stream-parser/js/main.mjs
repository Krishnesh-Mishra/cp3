// sse-stream-parser (js entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, parse each `data:` payload
// with JSON.parse, and fold id+score.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer string + start offset; append chunk; repeatedly find "\n\n"
// from start; parse the data: payload; h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: buffer=buffer[start:], start=0.
// At the end, flush any remaining non-empty event.
//
// Run: node main.mjs
//
// Expected output (two lines):
// 300000
// 150657

const EVENTS = 300000;
const MOD = 1000003;
const COMPACT_AT = 65536;

const parts = new Array(EVENTS);
for (let n = 0; n < EVENTS; n++) {
  const score = (n * 37) % 100000;
  const payload =
    '{"id":' + n + ',"v":"t' + (n % 1000) + '","score":' + score + "}";
  parts[n] = "id: " + n + "\n" + "data: " + payload + "\n\n";
}
const text = parts.join("");
const textLen = text.length;

let h = 0;
let count = 0;
let buf = "";
let start = 0;
let pos = 0;
let state = 12345;

while (pos < textLen) {
  state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
  let size = 1 + (state % 113);
  if (pos + size > textLen) {
    size = textLen - pos;
  }
  buf += text.slice(pos, pos + size);
  pos += size;

  for (;;) {
    const idx = buf.indexOf("\n\n", start);
    if (idx < 0) {
      break;
    }
    const event = buf.slice(start, idx);
    const d = event.indexOf("data: ");
    const payload = event.slice(d + 6);
    const ev = JSON.parse(payload);
    h = (h * 31 + ev.id + ev.score) % MOD;
    count++;
    start = idx + 2;
  }

  if (start > COMPACT_AT) {
    buf = buf.slice(start);
    start = 0;
  }
}

if (start < buf.length) {
  const event = buf.slice(start);
  const d = event.indexOf("data: ");
  const payload = event.slice(d + 6);
  const ev = JSON.parse(payload);
  h = (h * 31 + ev.id + ev.score) % MOD;
  count++;
}

console.log(count);
console.log(h);
