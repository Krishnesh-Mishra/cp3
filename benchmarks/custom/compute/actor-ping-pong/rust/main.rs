// actor-ping-pong (rust entry) -- two actors exchanging messages.
//
// Rust std has no async runtime or executor (and no tokio is used), so
// the actors are two threads and each direction is a one-slot
// rendezvous (Mutex + Condvar, full flag + value): to_pong carries
// ping -> pong, to_ping carries pong -> ping. A put waits while its
// slot is full, a take waits while its slot is empty; strict
// alternation means at most one message is in flight, so neither side
// ever blocks except to rendezvous with the other actor. Same
// workload and same output as every other entry (see the task README).

use std::sync::{Arc, Condvar, Mutex};
use std::thread;

const ROUNDS: i64 = 750000;
const MOD: i64 = 1000000007;

struct SlotState {
    full: bool,
    value: i64,
}

struct Slot {
    state: Mutex<SlotState>,
    cv: Condvar,
}

impl Slot {
    fn new() -> Slot {
        Slot {
            state: Mutex::new(SlotState { full: false, value: 0 }),
            cv: Condvar::new(),
        }
    }

    fn put(&self, v: i64) {
        let mut state = self.state.lock().expect("slot lock poisoned");
        while state.full {
            state = self.cv.wait(state).expect("slot lock poisoned");
        }
        state.value = v;
        state.full = true;
        drop(state);
        self.cv.notify_one();
    }

    fn take(&self) -> i64 {
        let mut state = self.state.lock().expect("slot lock poisoned");
        while !state.full {
            state = self.cv.wait(state).expect("slot lock poisoned");
        }
        let v = state.value;
        state.full = false;
        drop(state);
        self.cv.notify_one();
        v
    }
}

fn pong(to_pong: Arc<Slot>, to_ping: Arc<Slot>) {
    for _i in 0..ROUNDS {
        let v = to_pong.take();
        to_ping.put(v + 1);
    }
}

fn main() {
    let to_pong = Arc::new(Slot::new());
    let to_ping = Arc::new(Slot::new());

    let pong_handle = {
        let to_pong = Arc::clone(&to_pong);
        let to_ping = Arc::clone(&to_ping);
        thread::spawn(move || pong(to_pong, to_ping))
    };

    let mut acc: i64 = 0;
    let mut last: i64 = 0;
    for r in 0..ROUNDS {
        to_pong.put(r);
        let reply = to_ping.take();
        acc = (acc + reply) % MOD;
        last = reply;
    }
    pong_handle.join().expect("pong panicked");

    println!("{acc}\n{last}");
}
