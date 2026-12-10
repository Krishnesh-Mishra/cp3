import std;

// worker-transfer (goose entry) -- 4 persistent thread_fn echo workers
// over goose's typed thread queues (one queue per type, so requests
// travel on the Request queue and echoes on the separate Reply queue,
// the bounded-async-queue pattern). Workers loop on qget<Request>
// until a kind=-1 sentinel, echoing a copy(req.data) on Reply.
//
// Goose struct adaptation (see README): a resizable struct field must
// be the final field, so one struct cannot carry both text and a
// nested values vector. The single final i64 vec `data` therefore
// carries the text character codes for kinds 0/2 and the number
// values for kind 1 -- the same element sequences and fold as the
// other entries, whose text/inner fields hold the same sequences.
// Replies arrive in completion order, so main slots them by id and
// folds in transfer order.

const WORKERS: i64 = 4;
const ROUNDS: i64 = 800;
const MOD: i64 = 1000003;

struct Request {
    id: i64,
    kind: i64,
    data: i64[>..],
}

struct Reply {
    id: i64,
    kind: i64,
    data: i64[>..],
}

thread_fn echo_worker() {
    while true {
        let req = qget<Request>();
        if req.kind < 0 { break; }
        qput(Reply { id: req.id, kind: req.kind, data: copy(req.data) });
    }
}

fn make_request(id: i64) -> Request {
    let kind = id % 3;
    var data: i64[>..] = [];
    if kind == 1 {
        var i: i64 = 0;
        while i < 1024 {
            data.push((i * 37 + id * 101) % 10007);
            i += 1;
        }
    } else {
        let n: i64 = if kind == 0 { 65536 } else { 32768 };
        var i: i64 = 0;
        while i < n {
            let code: i64 = if kind == 0 { 97 + ((i * 7 + id * 13) % 26) } else { 33 + ((i * 31 + id * 17) % 94) };
            data.push(code);
            i += 1;
        }
    }
    return Request { id: id, kind: kind, data: data };
}

fn fold_slot(total: i64, reply: Reply) -> i64 {
    var t = (total * 31 + reply.kind) % MOD;
    var sum: i64 = 0;
    var i: i64 = 0;
    while i < reply.data.len {
        sum += reply.data[i];
        i += 1;
    }
    t = (t * 31 + reply.data.len) % MOD;
    t = (t * 31 + reply.data[0]) % MOD;
    t = (t * 31 + reply.data[reply.data.len - 1]) % MOD;
    t = (t * 31 + (sum % MOD)) % MOD;
    return t;
}

fn main() {
    let w0 = thread_spawn(echo_worker);
    let w1 = thread_spawn(echo_worker);
    let w2 = thread_spawn(echo_worker);
    let w3 = thread_spawn(echo_worker);

    var total: i64 = 0;
    var round: i64 = 0;
    while round < ROUNDS {
        var w: i64 = 0;
        while w < WORKERS {
            qput(make_request(round * WORKERS + w));
            w += 1;
        }
        var slots0: Reply = Reply { id: -1, kind: 0, data: [] };
        var slots1: Reply = Reply { id: -1, kind: 0, data: [] };
        var slots2: Reply = Reply { id: -1, kind: 0, data: [] };
        var slots3: Reply = Reply { id: -1, kind: 0, data: [] };
        var got: i64 = 0;
        while got < WORKERS {
            let reply = qget<Reply>();
            let slot = reply.id - round * WORKERS;
            if slot == 0 { slots0 = copy(reply); }
            if slot == 1 { slots1 = copy(reply); }
            if slot == 2 { slots2 = copy(reply); }
            if slot == 3 { slots3 = copy(reply); }
            got += 1;
        }
        total = fold_slot(total, copy(slots0));
        total = fold_slot(total, copy(slots1));
        total = fold_slot(total, copy(slots2));
        total = fold_slot(total, copy(slots3));
        round += 1;
    }

    var s: i64 = 0;
    while s < WORKERS {
        qput(Request { id: -1, kind: -1, data: [] });
        s += 1;
    }
    assert(thread_wait(w0));
    assert(thread_wait(w1));
    assert(thread_wait(w2));
    assert(thread_wait(w3));
    print(ROUNDS * WORKERS);
    print(total);
}
