import std;

// actor-ping-pong (goose entry) -- two actors exchanging messages.
//
// Goose actors are threads over typed queues, one queue per element
// type, so the two directions travel on two distinct types: Request
// (ping -> pong) and Reply (pong -> ping), each wrapping the i64
// payload. Main is the ping actor (qput a Request, qget the Reply,
// fold it) and the pong thread is the other actor (qget a Request,
// qput a Reply holding value + 1). Strict alternation means at most
// one message is in flight in each direction. Same workload and same
// output as every other entry.

const ROUNDS: i64 = 750000;
const MOD: i64 = 1000000007;

struct Request {
    v: i64,
}

struct Reply {
    v: i64,
}

thread_fn pong() {
    var i: i64 = 0;
    while i < ROUNDS {
        let req = qget<Request>();
        qput(Reply { v: req.v + 1 });
        i += 1;
    }
}

fn main() {
    let pong_thread = thread_spawn(pong);

    var acc: i64 = 0;
    var last: i64 = 0;
    var r: i64 = 0;
    while r < ROUNDS {
        qput(Request { v: r });
        let reply = qget<Reply>();
        acc = (acc + reply.v) % MOD;
        last = reply.v;
        r += 1;
    }

    assert(thread_wait(pong_thread));
    print(acc);
    print(last);
}
