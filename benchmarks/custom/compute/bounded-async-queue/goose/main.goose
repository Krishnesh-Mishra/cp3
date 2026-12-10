import std;

// bounded-async-queue (goose entry) -- a bounded queue with
// backpressure over goose's typed thread queues. The data queue is the
// i64 queue with its limit set to CAP (qlimit<i64>(CAP)): qput returns
// false, queueing nothing, while the queue holds CAP items, and qget
// blocks while it is empty. Four producers each put PER_PRODUCER items
// (value p * PER_PRODUCER + i, so 0..999,999 exactly once), retrying
// qput until a consumer frees a slot -- that retry loop is goose's
// spelling of suspend-when-full (qput has no blocking form). Two
// consumers take items until main, after joining the producers, queues
// one -1 sentinel per consumer, folding a local count and sum each and
// reporting them on a Result queue. No sleeps: queue throughput is the
// measure.
//
// Mechanism differences from the other entries (see the task README):
// goose thread_fn workers take no arguments, so a producer's index
// travels on its own ProducerArg queue and each consumer's result on a
// Result queue (one queue per type; the i64 data queue must carry only
// data and sentinels). Goose has no shared-counter/atomic surface to
// run the last-finisher-closes protocol across threads, so main joins
// the producers and queues the sentinels itself.
//
// Same workload and same output as every other language entry.

const CAP: i64 = 64;
const PRODUCERS: i64 = 4;
const PER_PRODUCER: i64 = 250000;
const CONSUMERS: i64 = 2;

struct ProducerArg {
    p: i64,
}

struct Result {
    count: i64,
    sum: i64,
}

thread_fn produce() {
    let arg = qget<ProducerArg>();
    var i: i64 = 0;
    while i < PER_PRODUCER {
        var ok = false;
        while !ok {
            ok = qput(arg.p * PER_PRODUCER + i);
        }
        i += 1;
    }
}

thread_fn consume() {
    var count: i64 = 0;
    var sum: i64 = 0;
    while true {
        let v = qget<i64>();
        if v < 0 { break; }
        count += 1;
        sum += v;
    }
    qput(Result { count: count, sum: sum });
}

fn main() {
    qlimit<i64>(CAP);

    let c0 = thread_spawn(consume);
    let c1 = thread_spawn(consume);

    qput(ProducerArg { p: 0 });
    let p0 = thread_spawn(produce);
    qput(ProducerArg { p: 1 });
    let p1 = thread_spawn(produce);
    qput(ProducerArg { p: 2 });
    let p2 = thread_spawn(produce);
    qput(ProducerArg { p: 3 });
    let p3 = thread_spawn(produce);

    assert(thread_wait(p0));
    assert(thread_wait(p1));
    assert(thread_wait(p2));
    assert(thread_wait(p3));

    let neg: i64 = -1;
    var s: i64 = 0;
    while s < CONSUMERS {
        var ok = false;
        while !ok {
            ok = qput(neg);
        }
        s += 1;
    }

    assert(thread_wait(c0));
    assert(thread_wait(c1));

    let r0 = qget<Result>();
    let r1 = qget<Result>();
    print(r0.count + r1.count);
    print(r0.sum + r1.sum);
}
