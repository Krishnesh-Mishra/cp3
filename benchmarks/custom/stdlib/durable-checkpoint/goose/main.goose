// durable-checkpoint (goose entry) -- kill-and-recover checkpointing.
//
// Modes (argv[1]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append_file: open, append, close),
//            print "READY 10000" (flushed), then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.
//
// Goose stdlib (os.goose) has no fsync: append_file closes (flushes to
// the OS) per record, and write_file_atomic (flushed + renamed over)
// initializes the log. That is process-kill durability, the property
// this case exercises; power-loss durability needs an fsync the stdlib
// does not expose yet.

import std;
import os;

const TOTAL: i64 = 20000;
const COMMIT_FIRST: i64 = 10000;
const PRIME: i64 = 1000003;

fn value(seq: i64) -> i64 {
    return (seq * 37 + 11) % 10007;
}

fn checksum(seq: i64, val: i64) -> i64 {
    return (seq * 1009 + val * 917 + 13) % PRIME;
}

fn make_line(seq: i64) -> u8[>..] {
    var line: u8[>..] = [];
    let val = value(seq);
    format(line, seq);
    line.push(44);
    format(line, val);
    line.push(44);
    format(line, checksum(seq, val));
    line.push(10);
    return line;
}

fn commit(seq: i64) {
    if !append_file("checkpoint.log", make_line(seq)) {
        abort("append_file failed");
    }
}

fn do_write() {
    // Atomic truncate: write_file_atomic flushes a new file beside the
    // log and renames it over, so the log is never half-truncated.
    var empty: u8[>..] = [];
    if !write_file_atomic("checkpoint.log", empty) {
        abort("write_file_atomic failed");
    }
    var seq: i64 = 0;
    while seq < COMMIT_FIRST {
        commit(seq);
        seq += 1;
    }
    print("READY 10000\n");
    flush_stdout();
    loop {
        sleep_ms(3600000);
    }
}

fn do_recover() {
    var fold: i64 = 0;
    var count: i64 = 0;
    var data: u8[>..] = [];
    if read_file("checkpoint.log", data) {
        var pos: i64 = 0;
        while pos < data.len {
            // Parse one "seq,value,checksum" line starting at pos.
            var fields: i64[>..] = [];
            var index: i64 = 0;
            var stray: bool = false;
            var started: bool = false;
            while pos < data.len && data[pos] != 10 {
                let byte_value = data[pos] as i64;
                if byte_value == 44 {
                    if index == 2 {
                        stray = true;
                    }
                    index += 1;
                    var field: i64 = 0;
                    fields.push(field);
                } else if byte_value >= 48 && byte_value <= 57 {
                    started = true;
                    if fields.len == 0 {
                        fields.push(0);
                    }
                    fields[fields.len - 1] = fields[fields.len - 1] * 10 + (byte_value - 48);
                } else {
                    stray = true;
                }
                pos += 1;
            }
            if pos < data.len {
                pos += 1;
            }
            if !started && fields.len == 0 {
                continue;
            }
            if stray || fields.len != 3 {
                abort("bad record in checkpoint.log");
            }
            let seq = fields[0];
            let val = fields[1];
            let chk = fields[2];
            if seq != count {
                abort("seq gap in checkpoint.log");
            }
            if val != value(seq) || chk != checksum(seq, val) {
                abort("checksum mismatch in checkpoint.log");
            }
            fold = (fold + val) % PRIME;
            count += 1;
        }
    }
    if count > TOTAL {
        abort("checkpoint.log has more than TOTAL records");
    }
    var seq: i64 = count;
    while seq < TOTAL {
        commit(seq);
        fold = (fold + value(seq)) % PRIME;
        seq += 1;
    }
    print(TOTAL);
    print(fold);
}

fn main() {
    let arguments = args();
    if arguments.len < 2 || (arguments[1] != "write" && arguments[1] != "recover") {
        write_stderr("usage: durable-checkpoint write|recover\n");
        abort("usage");
    }
    if arguments[1] == "write" {
        do_write();
    } else {
        do_recover();
    }
}
