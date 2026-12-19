"""durable-checkpoint (python entry) -- kill-and-recover checkpointing.

Modes (argv[1]):
  write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
           one commit per record (append line + flush + os.fsync), print
           "READY 10000" (flushed), then block forever.
  recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and every
           checksum is valid, append records k..TOTAL-1 with the same
           commit, then print the final count and fold (two lines).

Record line: seq,value,checksum
  value    = (seq * 37 + 11) % 10007
  checksum = (seq * 1009 + value * 917 + 13) % 1000003
Fold: sum(values over all TOTAL records) % 1000003.
"""

import os
import sys
import time

TOTAL = 20000
COMMIT_FIRST = 10000
PRIME = 1000003
LOG = "checkpoint.log"
TMP = "checkpoint.log.tmp"


def value(seq):
    return (seq * 37 + 11) % 10007


def checksum(seq, val):
    return (seq * 1009 + val * 917 + 13) % PRIME


def line(seq):
    val = value(seq)
    return f"{seq},{val},{checksum(seq, val)}\n"


def init_log():
    # Atomic truncate: flush+fsync an empty tmp file, then rename it over
    # the log (os.replace), so the log is never observed half-truncated.
    with open(TMP, "w", encoding="utf-8", newline="\n") as tmp:
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(TMP, LOG)


def commit(handle, seq):
    handle.write(line(seq))
    handle.flush()
    os.fsync(handle.fileno())


def do_write():
    init_log()
    with open(LOG, "a", encoding="utf-8", newline="\n") as handle:
        for seq in range(COMMIT_FIRST):
            commit(handle, seq)
        print(f"READY {COMMIT_FIRST}", flush=True)
        while True:
            time.sleep(3600)


def do_recover():
    fold = 0
    count = 0
    if os.path.exists(LOG):
        with open(LOG, "r", encoding="utf-8", newline="\n") as handle:
            for raw in handle:
                raw = raw.strip()
                if not raw:
                    continue
                parts = raw.split(",")
                if len(parts) != 3:
                    raise ValueError(f"bad record: {raw!r}")
                seq = int(parts[0])
                val = int(parts[1])
                chk = int(parts[2])
                if seq != count:
                    raise ValueError(f"seq gap: expected {count}, got {seq}")
                if val != value(seq) or chk != checksum(seq, val):
                    raise ValueError(f"checksum mismatch at seq {seq}")
                fold = (fold + val) % PRIME
                count += 1
    if count > TOTAL:
        raise ValueError(f"log has {count} records, more than TOTAL={TOTAL}")
    with open(LOG, "a", encoding="utf-8", newline="\n") as handle:
        for seq in range(count, TOTAL):
            commit(handle, seq)
            fold = (fold + value(seq)) % PRIME
    print(TOTAL)
    print(fold)


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("write", "recover"):
        print("usage: main.py write|recover", file=sys.stderr)
        return 2
    if sys.argv[1] == "write":
        do_write()
    else:
        do_recover()
    return 0


if __name__ == "__main__":
    sys.exit(main())
