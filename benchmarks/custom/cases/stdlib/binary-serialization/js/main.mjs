// binary-serialization (js entry) -- generate 80,000 records, encode them
// two-pass into one exact-size Uint8Array via DataView (little-endian),
// decode sequentially verifying every field (floats by raw bits), and fold.
//
// Run: node main.mjs
// Format (LE): u32le count; per record u8 flags (bit0 hasOpt, bits1-3
// tagCount), i32le id, f64le score, u16le nameLen + name bytes, per tag
// u16le len + bytes, optional f64le optScore.

const RECORDS = 80000;
const MOD = 1000000007;
const MOD_SMALL = 1000003;

const encoder = new TextEncoder();
const scratch = new DataView(new ArrayBuffer(8));

function bitsLoHi(x) {
  scratch.setFloat64(0, x, true);
  return [scratch.getUint32(0, true), scratch.getUint32(4, true)];
}

function check(cond, msg) {
  if (!cond) throw new Error(msg);
}

const records = [];
for (let i = 0; i < RECORDS; i++) {
  const tags = [];
  for (let t = 0; t < i % 5; t++) tags.push(encoder.encode(`t${t}`));
  records.push({
    id: i,
    score: ((i * 37) % 100000) / 1000.0,
    name: encoder.encode(`rec-${i}`),
    tags,
    hasOpt: i % 3 === 0,
    opt: i % 3 === 0 ? ((i * 53) % 10000) / 1000.0 : 0.0,
  });
}

let size = 4;
for (const r of records) {
  size += 1 + 4 + 8 + 2 + r.name.length;
  for (const tag of r.tags) size += 2 + tag.length;
  if (r.hasOpt) size += 8;
}

const buf = new Uint8Array(size);
const view = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
let pos = 0;
view.setUint32(pos, RECORDS, true);
pos += 4;
for (const r of records) {
  view.setUint8(pos, (r.hasOpt ? 1 : 0) | (r.tags.length << 1));
  pos += 1;
  view.setInt32(pos, r.id, true);
  pos += 4;
  view.setFloat64(pos, r.score, true);
  pos += 8;
  view.setUint16(pos, r.name.length, true);
  pos += 2;
  buf.set(r.name, pos);
  pos += r.name.length;
  for (const tag of r.tags) {
    view.setUint16(pos, tag.length, true);
    pos += 2;
    buf.set(tag, pos);
    pos += tag.length;
  }
  if (r.hasOpt) {
    view.setFloat64(pos, r.opt, true);
    pos += 8;
  }
}
check(pos === size, "encode length");

const encodedLength = buf.length;
let idSum = 0;
let bitsFold = 0;
let nameHash = 0;

pos = 0;
check(view.getUint32(pos, true) === RECORDS, "count");
pos += 4;
for (const r of records) {
  const flags = view.getUint8(pos);
  pos += 1;
  check(flags === ((r.hasOpt ? 1 : 0) | (r.tags.length << 1)), "flags");
  const id = view.getInt32(pos, true);
  pos += 4;
  check(id === r.id, "id");
  idSum = (idSum + id) % MOD;
  const scorePos = pos;
  const score = view.getFloat64(pos, true);
  pos += 8;
  const [lo, hi] = bitsLoHi(score);
  const dLo = view.getUint32(scorePos, true);
  const dHi = view.getUint32(scorePos + 4, true);
  check(lo === dLo && hi === dHi, "score bits");
  const [oLo, oHi] = bitsLoHi(r.score);
  check(dLo === oLo && dHi === oHi, "score orig bits");
  bitsFold = (bitsFold * 31 + (dLo % MOD_SMALL) + (dHi % MOD_SMALL)) % MOD;
  const nameLen = view.getUint16(pos, true);
  pos += 2;
  check(nameLen === r.name.length, "name len");
  for (let k = 0; k < nameLen; k++) {
    const b = buf[pos];
    check(b === r.name[k], "name byte");
    nameHash = (nameHash * 31 + b) % MOD_SMALL;
    pos += 1;
  }
  for (const tag of r.tags) {
    const tagLen = view.getUint16(pos, true);
    pos += 2;
    check(tagLen === tag.length, "tag len");
    for (let k = 0; k < tagLen; k++) {
      const b = buf[pos];
      check(b === tag[k], "tag byte");
      nameHash = (nameHash * 31 + b) % MOD_SMALL;
      pos += 1;
    }
  }
  if (r.hasOpt) {
    const optPos = pos;
    view.getFloat64(pos, true);
    pos += 8;
    const odLo = view.getUint32(optPos, true);
    const odHi = view.getUint32(optPos + 4, true);
    const [ooLo, ooHi] = bitsLoHi(r.opt);
    check(odLo === ooLo && odHi === ooHi, "opt bits");
    bitsFold = (bitsFold * 31 + (odLo % MOD_SMALL) + (odHi % MOD_SMALL)) % MOD;
  }
}
check(pos === encodedLength, "decode length");

console.log(encodedLength);
console.log(idSum);
console.log(bitsFold);
console.log(nameHash);
