// durable-checkpoint (js entry) -- kill-and-recover checkpointing.
//
// Modes (argv[2]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append line + fs.fsyncSync), write
//            "READY 10000" synchronously to stdout, then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.

import fs from "node:fs";

const TOTAL = 20000;
const COMMIT_FIRST = 10000;
const PRIME = 1000003;
const LOG = "checkpoint.log";
const TMP = "checkpoint.log.tmp";

function value(seq) {
  return (seq * 37 + 11) % 10007;
}

function checksum(seq, val) {
  return (seq * 1009 + val * 917 + 13) % PRIME;
}

function line(seq) {
  const val = value(seq);
  return `${seq},${val},${checksum(seq, val)}\n`;
}

function initLog() {
  // Atomic truncate: fsync an empty tmp file, then renameSync it over the
  // log, so the log is never observed half-truncated.
  const fd = fs.openSync(TMP, "w");
  fs.fsyncSync(fd);
  fs.closeSync(fd);
  fs.renameSync(TMP, LOG);
}

function commit(fd, seq) {
  fs.writeSync(fd, line(seq));
  fs.fsyncSync(fd);
}

function doWrite() {
  initLog();
  const fd = fs.openSync(LOG, "a");
  for (let seq = 0; seq < COMMIT_FIRST; seq++) {
    commit(fd, seq);
  }
  fs.writeSync(1, `READY ${COMMIT_FIRST}\n`);
  setInterval(() => {}, 3600000);
}

function doRecover() {
  let fold = 0;
  let count = 0;
  if (fs.existsSync(LOG)) {
    const text = fs.readFileSync(LOG, "utf8");
    for (const raw of text.split("\n")) {
      const trimmed = raw.trim();
      if (!trimmed) continue;
      const parts = trimmed.split(",");
      if (parts.length !== 3) throw new Error(`bad record: ${trimmed}`);
      const seq = Number(parts[0]);
      const val = Number(parts[1]);
      const chk = Number(parts[2]);
      if (seq !== count) throw new Error(`seq gap: expected ${count}, got ${seq}`);
      if (val !== value(seq) || chk !== checksum(seq, val)) {
        throw new Error(`checksum mismatch at seq ${seq}`);
      }
      fold = (fold + val) % PRIME;
      count += 1;
    }
  }
  if (count > TOTAL) throw new Error(`log has ${count} records, more than TOTAL=${TOTAL}`);
  const fd = fs.openSync(LOG, "a");
  for (let seq = count; seq < TOTAL; seq++) {
    commit(fd, seq);
    fold = (fold + value(seq)) % PRIME;
  }
  fs.closeSync(fd);
  console.log(TOTAL);
  console.log(fold);
}

const mode = process.argv[2];
if (mode === "write") {
  doWrite();
} else if (mode === "recover") {
  doRecover();
} else {
  console.error("usage: node main.mjs write|recover");
  process.exit(2);
}
