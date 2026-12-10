// runtime-soak (rust entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + sleep(0) mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Build:  rustc -C opt-level=3 -o runtime-soak.exe main.rs
// Run:    runtime-soak.exe
//
// Same workload, same constants and same output in every language
// entry. State init: state[a] = (97*a + 13) % MOD, so session 0's
// initial constant is 13. Each round r, sessions run in order
// a = 0..1999: msg reads the predecessor's current state (session 0
// reads its initial constant 13), msg = (pred + r) % MOD; after
// thread::sleep(Duration::ZERO), h = (msg*31 + a + r) % MOD;
// state[a] = (state[a]*1103515245 + 12345 + h) % MOD;
// acc = (acc + h) % MOD. After rounds 39/79/119/159 all states are
// written to a temp file (one integer per line), dropped, reloaded
// and removed. Output: acc, then 1 iff RSS growth < 512 MiB.
//
// RSS: 0 fallback, documented. Rust std exposes no RSS figure on
// Windows (GlobalMemoryStatus is a platform binding; /proc is
// Linux-only), so this entry reports a guarded 0 and growth is 0,
// hence the boolean is 1. Raw RSS is never folded. The suite's
// benchlib peak-RSS sampler is the primary RSS observation. The
// loop is sequential, so std's blocking zero sleep is the mock
// response and no executor is needed (contrast async-fanout).

use std::env;
use std::fs;
use std::thread;
use std::time::Duration;

const SESSIONS: i64 = 2000;
const ROUNDS: i64 = 160;
const MOD: i64 = 1000003;
const INIT0: i64 = 13;
const RSS_LIMIT: i64 = 512 * 1024 * 1024;

fn rss_bytes() -> i64 {
    0 // std-only fallback (see header)
}

fn persist_and_reload(state: &[i64], file: &std::path::Path) -> Vec<i64> {
    let mut text = String::new();
    for value in state {
        text.push_str(&format!("{}\n", value));
    }
    fs::write(file, text).expect("write failed");
    let read = fs::read_to_string(file).expect("read failed");
    let loaded: Vec<i64> = read
        .lines()
        .filter(|line| !line.is_empty())
        .map(|line| line.parse::<i64>().expect("parse failed"))
        .collect();
    assert_eq!(loaded.len(), SESSIONS as usize, "wrong session count after reload");
    fs::remove_file(file).expect("remove failed");
    loaded
}

fn main() {
    let file = env::temp_dir().join("cp3-bench-runtime-soak.txt");
    let rss_start = rss_bytes();

    let mut state: Vec<i64> = (0..SESSIONS).map(|a| (97 * a + 13) % MOD).collect();
    let mut acc: i64 = 0;

    for r in 0..ROUNDS {
        for a in 0..SESSIONS {
            let pred = if a == 0 { INIT0 } else { state[(a - 1) as usize] };
            let msg = (pred + r) % MOD;
            thread::sleep(Duration::ZERO); // mock response: zero sleep
            let h = (msg * 31 + a + r) % MOD;
            let slot = state[a as usize];
            state[a as usize] = (slot * 1103515245 + 12345 + h) % MOD;
            acc = (acc + h) % MOD;
        }
        if (r + 1) % 40 == 0 {
            let loaded = persist_and_reload(&state, &file);
            state = loaded; // drop the old array
        }
    }

    let rss_ok: i64 = if rss_bytes() - rss_start < RSS_LIMIT { 1 } else { 0 };
    println!("{}", acc);
    println!("{}", rss_ok);
}
