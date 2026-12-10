// durable-checkpoint (rust entry) -- kill-and-recover checkpointing.
//
// Modes (argv[1]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append line + File::sync_all), print
//            "READY 10000" (flushed), then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.

use std::env;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Write};
use std::thread;
use std::time::Duration;

const TOTAL: i64 = 20000;
const COMMIT_FIRST: i64 = 10000;
const PRIME: i64 = 1000003;
const LOG: &str = "checkpoint.log";
const TMP: &str = "checkpoint.log.tmp";

fn value(seq: i64) -> i64 {
    (seq * 37 + 11) % 10007
}

fn checksum(seq: i64, val: i64) -> i64 {
    (seq * 1009 + val * 917 + 13) % PRIME
}

fn line(seq: i64) -> String {
    let val = value(seq);
    format!("{},{},{}\n", seq, val, checksum(seq, val))
}

fn init_log() -> io::Result<()> {
    // Atomic truncate: sync_all an empty tmp file, then rename it over
    // the log, so the log is never observed half-truncated.
    let tmp = File::create(TMP)?;
    tmp.sync_all()?;
    drop(tmp);
    fs::rename(TMP, LOG)
}

fn commit(handle: &mut File, seq: i64) -> io::Result<()> {
    handle.write_all(line(seq).as_bytes())?;
    handle.sync_all()
}

fn do_write() -> io::Result<()> {
    init_log()?;
    let mut handle = OpenOptions::new().append(true).create(true).open(LOG)?;
    for seq in 0..COMMIT_FIRST {
        commit(&mut handle, seq)?;
    }
    println!("READY {}", COMMIT_FIRST);
    io::stdout().flush()?;
    loop {
        thread::sleep(Duration::from_secs(3600));
    }
}

fn do_recover() -> io::Result<()> {
    let mut fold: i64 = 0;
    let mut count: i64 = 0;
    if let Ok(text) = fs::read_to_string(LOG) {
        for raw in text.lines() {
            let trimmed = raw.trim();
            if trimmed.is_empty() {
                continue;
            }
            let parts: Vec<&str> = trimmed.split(',').collect();
            if parts.len() != 3 {
                return Err(io::Error::new(io::ErrorKind::InvalidData, format!("bad record: {}", trimmed)));
            }
            let seq: i64 = parts[0].trim().parse().map_err(|_| io::Error::new(io::ErrorKind::InvalidData, format!("bad record: {}", trimmed)))?;
            let val: i64 = parts[1].trim().parse().map_err(|_| io::Error::new(io::ErrorKind::InvalidData, format!("bad record: {}", trimmed)))?;
            let chk: i64 = parts[2].trim().parse().map_err(|_| io::Error::new(io::ErrorKind::InvalidData, format!("bad record: {}", trimmed)))?;
            if seq != count {
                return Err(io::Error::new(io::ErrorKind::InvalidData, format!("seq gap: expected {}, got {}", count, seq)));
            }
            if val != value(seq) || chk != checksum(seq, val) {
                return Err(io::Error::new(io::ErrorKind::InvalidData, format!("checksum mismatch at seq {}", seq)));
            }
            fold = (fold + val) % PRIME;
            count += 1;
        }
    }
    if count > TOTAL {
        return Err(io::Error::new(io::ErrorKind::InvalidData, format!("log has {} records, more than TOTAL={}", count, TOTAL)));
    }
    let mut handle = OpenOptions::new().append(true).create(true).open(LOG)?;
    for seq in count..TOTAL {
        commit(&mut handle, seq)?;
        fold = (fold + value(seq)) % PRIME;
    }
    println!("{}", TOTAL);
    println!("{}", fold);
    Ok(())
}

fn main() {
    let args: Vec<String> = env::args().collect();
    if args.len() < 2 || (args[1] != "write" && args[1] != "recover") {
        eprintln!("usage: durable-checkpoint write|recover");
        std::process::exit(2);
    }
    let result = if args[1] == "write" { do_write() } else { do_recover() };
    if let Err(err) = result {
        eprintln!("{}", err);
        std::process::exit(1);
    }
}
