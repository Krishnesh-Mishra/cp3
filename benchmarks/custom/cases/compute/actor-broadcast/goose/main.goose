import std;

// actor-broadcast (goose entry) -- forced deviation: Goose has no
// closures and no async functions, so a subscriber is not a callback
// value. Each of the SUBS subscribers is a Subscriber struct {id}
// (id is the captured subscriber index) in one shared array, and the
// payload is one shared array of ASCII codes (code =
// 32 + ((i * 37) % 95) for i in 0..1023) instead of a string value,
// which is the codes spelling the other goose string entries use.
// The broadcast await-equivalent is one long-lived handler thread
// (the bounded-async-queue goose spelling): main queues the next
// subscriber, the worker hashes the shared payload there and queues
// the hash back, and main blocks on the result queue before the next
// invocation, so the fold order is exactly b = 0..14, s = 0..1999 as
// in every other entry. A thread per invocation is not used: it
// measured 239482 ms standalone for these 30,000 invocations, so the
// single reused worker is goose's thread equivalent. The worker
// stops on a Subscriber{id: -1} sentinel queued by main at the end.

const SUBS: i64 = 2000;
const BROADCASTS: i64 = 15;
const PAYLOAD_LEN: i64 = 1024;
const MOD: i64 = 1000000007;

struct Subscriber {
    id: i64,
}

var payload: i64[>..] = [];
var subs: Subscriber[>..] = [];
var total: i64 = 0;
var invocations: i64 = 0;

thread_fn handle_worker() {
    while true {
        let sub = qget<Subscriber>();
        if sub.id < 0 { break; }
        var h: i64 = 0;
        var i: i64 = 0;
        while i < PAYLOAD_LEN {
            h = (h * 31 + payload[i]) % MOD;
            i += 1;
        }
        qput(h);
    }
}

fn main() {
    var pi: i64 = 0;
    while pi < PAYLOAD_LEN {
        payload.push(32 + ((pi * 37) % 95));
        pi += 1;
    }

    var s: i64 = 0;
    while s < SUBS {
        subs.push(Subscriber { id: s });
        s += 1;
    }

    let worker = thread_spawn(handle_worker);

    var b: i64 = 0;
    while b < BROADCASTS {
        var t: i64 = 0;
        while t < SUBS {
            let sub = subs[t];
            qput(sub);
            let h = qget<i64>();
            total = (total * 31 + h + sub.id) % MOD;
            invocations += 1;
            t += 1;
        }
        b += 1;
    }

    qput(Subscriber { id: -1 });
    assert(thread_wait(worker));

    print(invocations);
    print(total);
}
