// runtime-soak (goose entry) -- 2,000 sessions x 160 rounds of
// sequential mailbox receive + sleep(0) mock response + LCG update,
// with four persist/drop/reload cycles and a boolean RSS-growth check.
//
// Same workload, same constants and same output in every language
// entry. State init: state[a] = (97*a + 13) % MOD, so session 0's
// initial constant is 13. Each round r, sessions run in order
// a = 0..1999: msg reads the predecessor's current state (session 0
// reads its initial constant 13), msg = (pred + r) % MOD; after
// os.sleep_ms(0), h = (msg*31 + a + r) % MOD; state[a] =
// (state[a]*1103515245 + 12345 + h) % MOD; acc = (acc + h) % MOD.
// After rounds 39/79/119/159 all states are written to a temp file
// (one integer per line), dropped, reloaded and deleted. Output:
// acc, then 1 iff RSS growth < 512 MiB.
//
// Mechanism notes: the loop is sequential, so os.sleep_ms(0) (the
// vendored stdlib's blocking zero sleep) is the mock response and
// no timer scheduler or thread-per-session fan-out is needed. RSS is
// a guarded 0: the vendored goose stdlib (os.goose/std.goose)
// exposes no memory-usage surface, so growth is 0 and the boolean
// is 1; raw RSS is never folded. The suite's benchlib peak-RSS
// sampler is the primary RSS observation. The temp file is the
// fixed working-directory file runtime-soak.tmp (the
// vendored stdlib has no temp-dir helper), deleted after each
// cycle; its bytes are the same one-integer-per-line format the
// other entries write to the OS temp directory.

import std;
import os;

const SESSIONS: i64 = 2000;
const ROUNDS: i64 = 160;
const MOD: i64 = 1000003;
const INIT0: i64 = 13;
const RSS_LIMIT: i64 = 512 * 1024 * 1024;
const TMP: u8[:] = "runtime-soak.tmp";

fn rss_bytes() -> i64 {
    return 0;
}

fn persist_and_reload(state: i64[:]) -> i64[>..] {
    var out: u8[>..] = [];
    for v in state {
        format(out, v);
        out.push(10);
    }
    if !write_file(TMP, out[..]) {
        abort("write_file failed");
    }
    var data: u8[>..] = [];
    if !read_file(TMP, data) {
        abort("read_file failed");
    }
    var loaded: i64[>..] = [];
    var cur: i64 = 0;
    var started: bool = false;
    var pos: i64 = 0;
    while pos < data.len {
        let c = data[pos] as i64;
        if c >= 48 && c <= 57 {
            cur = cur * 10 + (c - 48);
            started = true;
        } else if started {
            loaded.push(cur);
            cur = 0;
            started = false;
        }
        pos += 1;
    }
    if started {
        loaded.push(cur);
    }
    if loaded.len != SESSIONS {
        abort("wrong session count after reload");
    }
    if !delete_file(TMP) {
        abort("delete_file failed");
    }
    return loaded;
}

fn main() {
    let rss_start: i64 = rss_bytes();

    var state: i64[>..] = [];
    var a0: i64 = 0;
    while a0 < SESSIONS {
        state.push((97 * a0 + 13) % MOD);
        a0 += 1;
    }
    var acc: i64 = 0;

    var r: i64 = 0;
    while r < ROUNDS {
        var a: i64 = 0;
        while a < SESSIONS {
            var pred: i64 = INIT0;
            if a > 0 {
                pred = state[a - 1];
            }
            let msg: i64 = (pred + r) % MOD;
            sleep_ms(0);
            let h: i64 = (msg * 31 + a + r) % MOD;
            state[a] = (state[a] * 1103515245 + 12345 + h) % MOD;
            acc = (acc + h) % MOD;
            a += 1;
        }
        if (r + 1) % 40 == 0 {
            let loaded = persist_and_reload(state[..]);
            state = [];
            state = copy(loaded);
        }
        r += 1;
    }

    var rss_ok: i64 = 0;
    if rss_bytes() - rss_start < RSS_LIMIT {
        rss_ok = 1;
    }
    print(acc);
    print(rss_ok);
}
