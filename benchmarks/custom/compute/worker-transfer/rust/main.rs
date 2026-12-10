// worker-transfer (rust entry) -- 4 persistent std::threads with
// std::sync::mpsc channels as the hand-rolled queues (Rust std has
// no worker message surface; see README).
//
// Build: rustc -O -o worker-transfer.exe main.rs
// Run:   worker-transfer.exe
use std::sync::mpsc;
use std::thread;

const WORKERS: i64 = 4;
const ROUNDS: i64 = 800;
const MOD: i64 = 1000003;

#[derive(Clone)]
struct Inner {
    values: Vec<i64>,
}

#[derive(Clone)]
struct Msg {
    id: i64,
    kind: i64,
    text: String,
    inner: Inner,
}

fn make_msg(t: i64) -> Msg {
    let kind = t % 3;
    if kind == 1 {
        let mut values = Vec::with_capacity(1024);
        for i in 0..1024 {
            values.push((i * 37 + t * 101) % 10007);
        }
        Msg { id: t, kind, text: String::new(), inner: Inner { values } }
    } else {
        let n = if kind == 0 { 65536 } else { 32768 };
        let mut text = String::with_capacity(n as usize);
        for i in 0..n {
            let code = if kind == 0 {
                97 + ((i * 7 + t * 13) % 26)
            } else {
                33 + ((i * 31 + t * 17) % 94)
            };
            text.push(code as u8 as char);
        }
        Msg { id: t, kind, text, inner: Inner { values: Vec::new() } }
    }
}

fn fold(reply: &Msg, total: i64) -> i64 {
    let mut total = (total * 31 + reply.kind) % MOD;
    let (length, first, last, s) = if reply.kind == 1 {
        let seq = &reply.inner.values;
        let mut s = 0;
        for v in seq {
            s += *v;
        }
        (seq.len() as i64, seq[0], seq[seq.len() - 1], s)
    } else {
        let bytes = reply.text.as_bytes();
        let mut s = 0i64;
        for b in bytes {
            s += i64::from(*b);
        }
        (
            bytes.len() as i64,
            i64::from(bytes[0]),
            i64::from(bytes[bytes.len() - 1]),
            s,
        )
    };
    total = (total * 31 + length) % MOD;
    total = (total * 31 + first) % MOD;
    total = (total * 31 + last) % MOD;
    total = (total * 31 + (s % MOD)) % MOD;
    total
}

fn main() {
    let mut senders = Vec::new();
    let mut receivers = Vec::new();
    let mut handles = Vec::new();
    for _ in 0..WORKERS {
        let (in_tx, in_rx) = mpsc::channel::<Msg>();
        let (out_tx, out_rx) = mpsc::channel::<Msg>();
        handles.push(thread::spawn(move || {
            for msg in in_rx {
                if msg.kind < 0 {
                    break;
                }
                let _ = out_tx.send(msg);
            }
        }));
        senders.push(in_tx);
        receivers.push(out_rx);
    }

    let mut total: i64 = 0;
    for round in 0..ROUNDS {
        for w in 0..WORKERS {
            let _ = senders[w as usize].send(make_msg(round * WORKERS + w));
        }
        for w in 0..WORKERS {
            let reply = receivers[w as usize].recv().expect("worker closed");
            total = fold(&reply, total);
        }
    }

    for tx in &senders {
        let _ = tx.send(Msg { id: -1, kind: -1, text: String::new(), inner: Inner { values: Vec::new() } });
    }
    drop(senders);
    for handle in handles {
        let _ = handle.join();
    }
    println!("{}\n{}", ROUNDS * WORKERS, total);
}
