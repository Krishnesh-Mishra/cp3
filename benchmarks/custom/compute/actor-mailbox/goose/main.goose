import std;

// actor-mailbox (goose entry) -- hand-rolled per-actor queues, simulated
// sequentially in main (no stdlib actor primitive is used). Each actor
// is an Actor struct holding its own i64[..128] queue array plus a head
// index (bounded field sized to CAP, as in the graph-adj-list entry;
// a resizable field is rejected there: "array elements may not be
// resizable: Actor", and a resizable field must be a struct's final
// field); the actors live in one Actor[>..] pool array.
//
// Phase 1 (sequential fill): MSGS messages; each draws target from a
// xorshift32 generator (seed 2654435769, shifts 13/17/5, masked to
// 32 bits each step on an i64 state holding the unsigned value) and
// enqueues value (msg * 31 + 7) % 10007 on that actor if its queue
// length (q.len minus head) is below CAP, else counts an overflow.
// Phase 2 (drain): passes over actors in index order, up to 64 items
// per actor per pass via head indices, folding drained values into
// sum. Plain loop: goose has no async yield between passes here.
//
// Same workload and same output as every other language entry (see
// the task README).

const ACTORS: i64 = 2000;
const CAP: i64 = 128;
const MSGS: i64 = 3000000;
const DRAIN_PER_PASS: i64 = 64;

struct Actor {
    head: i64,
    q: i64[..128],
}

var pool: Actor[>..] = [];

fn main() {
    for a in ACTORS {
        pool.push(Actor { head: 0, q: [] });
    }

    var state: i64 = 2654435769;
    var overflow: i64 = 0;
    for msg in MSGS {
        state = state ^ ((state << 13) & 4294967295);
        state = state ^ (state >> 17);
        state = state ^ ((state << 5) & 4294967295);
        state = state & 4294967295;
        let target: i64 = state % ACTORS;
        let value: i64 = (msg * 31 + 7) % 10007;
        if pool[target].q.len - pool[target].head < CAP {
            pool[target].q.push(value);
        } else {
            overflow += 1;
        }
    }

    var drained: i64 = 0;
    var sum: i64 = 0;
    while true {
        var drainedThisPass: i64 = 0;
        for actor in ACTORS {
            var taken: i64 = 0;
            while taken < DRAIN_PER_PASS && pool[actor].head < pool[actor].q.len {
                sum += pool[actor].q[pool[actor].head];
                pool[actor].head += 1;
                drained += 1;
                drainedThisPass += 1;
                taken += 1;
            }
        }
        if drainedThisPass == 0 { break; }
    }

    print(drained);
    print(sum);
    print(overflow);
}
