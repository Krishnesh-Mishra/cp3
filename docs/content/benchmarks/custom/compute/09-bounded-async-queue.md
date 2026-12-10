---
title: "bounded-async-queue"
description: "A circular buffer of CAP slots shared by 4 producers and 2 consumers. A producer whose put finds the buffer full suspends until a consumer frees a slot; a consumer whose take..."
---
A circular buffer of `CAP` slots shared by 4 producers and 2 consumers.
A producer whose `put` finds the buffer full suspends until a consumer
frees a slot; a consumer whose `take` finds it empty suspends until a
producer fills it. When the buffer is neither full nor empty, puts and
takes complete immediately, so there are no sleeps or timers anywhere:
queue throughput (suspend/resume + handoff per item) is the measure.
The bounded queue, its waiter lists and the backpressure protocol are
hand-written in every entry; no ready-made bounded queue
(`ArrayBlockingQueue`, `queue.Queue`, a buffered Go channel, a Rust
`sync_channel`, ...) is used anywhere.

Workload, identical in every entry:

- Constants: `CAP = 64`, `PRODUCERS = 4`, `PER_PRODUCER = 250000`,
  `CONSUMERS = 2`, total `1000000` items.
- Generation: producer `p` (`0..3`) puts, for `i` in `0..249999`, the
  value `v = p * 250000 + i` - so the values `0..999999` pass through
  the queue exactly once each, in no particular interleaving.
- Queue: circular buffer, `head`/`count` indices; `put` waits while
  `count == CAP`, then stores at `(head + count) % CAP` and wakes one
  consumer; `take` waits while `count == 0` (and returns the `-1`
  sentinel once the queue is closed and empty), then removes at
  `head`, advances `head`, and wakes one producer. `close()` sets the
  closed flag and wakes every waiting consumer.
- Termination: the last producer to finish closes the queue. Each
  consumer folds a local `count` and `sum` until it takes the sentinel,
  then stores them in its own result slot; the totals are the sums of
  the two slots.
- Output structure: two lines, the total count then the total sum.

Expected stdout (2 lines):

```
1000000
499999500000
```

`499999500000 = 1000000 * 999999 / 2`, the sum of `0..999999`.
Run: `python benchmarks/runner/run_benchmark.py --only bounded-async-queue`

## Per-language mechanisms (the unavoidable differences)

The constants, generation, loop/fold structure and output are identical
in all 8 entries. Only the suspension mechanism differs, because the
languages split into single-threaded async runtimes and threaded ones:

- **cp3**: `async` producers/consumers on the event loop. Waiters are
  hand-rolled lists of `Promise.withResolvers<i64>()` resolvers (dummy
  `i64` payload, resolved with `0`); `put`/`take` await a fresh waiter
  promise while full/empty and resolve the head waiter's promise to
  wake it. The last consumer to finish resolves a `done` promise the
  top-level body awaits - no `Promise.all` over a runtime-built array.
- **JavaScript**: same shape with `Promise.withResolvers()` waiter
  lists (`shift()` wakes the head waiter).
- **Python**: same shape with `asyncio` futures as waiters
  (`create_future()` per wait, `set_result(0)` to wake); tasks are
  created for the 2 consumers, then the 4 producers.
- **C++**: threads parked on `std::condition_variable`s
  (`notFull`/`notEmpty`) around a mutex - the blocking-thread spelling
  of the same full/empty waits.
- **Rust**: `std::thread` + `Mutex`/`Condvar` pair, same protocol;
  the last producer is detected with an `AtomicI64` counter. Std only,
  no tokio.
- **Go**: goroutines parked on `sync.Cond` (`notFull`/`notEmpty`) -
  deliberately not a buffered channel, so the queue is written out the
  same way as in C++/Rust/Java; the last producer is detected with an
  `atomic.Int64` counter.
- **Java**: threads parked on one monitor (`synchronized` +
  `wait`/`notifyAll`); a single monitor serves both waits, so wakeups
  are `notifyAll()` and the `while` recheck absorbs the extras.
- **Goose**: typed thread queues carry the mechanism. The data queue
  is the `i64` queue with `qlimit<i64>(64)`: `qget` blocks while empty
  and `qput` returns `false` (queueing nothing) while the queue holds
  64 items, so a producer retries `qput` until a consumer frees a slot
  - a busy retry, since `qput` has no blocking form. Two further goose
  constraints shape the entry: a `thread_fn` takes no arguments and
  every queue element type gets its own queue, so producer indices
  travel on a `ProducerArg` queue, consumer results on a `Result`
  queue, and the `i64` data queue carries only data plus the `-1`
  sentinels. Goose has no atomic/shared-counter surface for the
  last-finisher-closes protocol, so `main` joins the producers with
  `thread_wait` and then queues one sentinel per consumer itself.

There are no omissions: every language in the compute set has an entry
(`omit` is empty in `runner.py`).

## cp3 notes (exact)

The queue is hand-rolled with waiter-resolver lists. The stdlib
collections cannot express this protocol: `Queue<T>` is
synchronous/unbounded and `RingBuffer` overwrites on full, so neither
is used as the mechanism.

Waiter promises use a dummy payload type: `Promise.withResolvers<void>()`
is rejected by the compiler, verbatim:

```
src/index.cp3:3:1: error: CP3420: the 'void' type is removed; annotate the return as 'undefined' instead
```

(reproduced standalone while authoring this case). The entry therefore
uses `Promise.withResolvers<i64>()` and resolves each waiter with `0`;
the payload is never read. With that spelling the entry builds clean
with `cp3c build src/index.cp3` and runs to the expected output - no
other cp3 diagnostic was hit.

## Standalone verification (authoring check)

One direct build+run per language (benchlib build commands, single
run, spawn-inclusive wall time on the authoring machine). All eight
printed exactly `1000000\n499999500000`:

| language | wall time |
| --- | --- |
| cpp | 2288 ms |
| rust | 1264 ms |
| go | 822 ms |
| java | 1287 ms |
| js | 334 ms |
| python | 2674 ms |
| cp3 | 642 ms |
| goose | 794 ms |

All runs are in the target band at the constants above, so no constant
adjustment was needed.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o bounded-async-queue.exe main.cpp
./bounded-async-queue.exe

# rust
rustc -C opt-level=3 -o bounded-async-queue.exe main.rs
./bounded-async-queue.exe

# go
go build -o bounded-async-queue.exe main.go
./bounded-async-queue.exe

# java
javac -d . Main.java
java -cp . Main

# js
node main.mjs

# python
python main.py

# cp3 (from this case's cp3/ folder; cp3c path per repo convention)
cp3c build src/index.cp3
./.cp3/out/index.exe

# goose (vendored binary lives in benchmarks/runner/goose/)
goose build -o bounded-async-queue.exe main.goose
./bounded-async-queue.exe
```

## Results

_Updated 2026-12-10T09:45:19 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * bounded-async-queue  expected = 1000000
499999500000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js          501.4    501.4   501.4    -  1.92x faster     45.0        -
  java        694.8    694.8   694.8    -  1.39x faster     38.3        3
  cpp         876.8    876.8   876.8    -  1.10x faster      5.2       25
  cp3         962.7    962.7   962.7    -      baseline    167.4      588
  rust       1021.6   1021.6  1021.6    -  1.06x slower      4.9      860
  python     1041.6   1041.6  1041.6    -  1.08x slower     22.4        -
  go         1051.0   1051.0  1051.0    -  1.09x slower      6.3     1774
  goose      1548.5   1548.5  1548.5    -  1.61x slower      4.5       58
    +  output verified: 8/8 match oracle '1000000\n499999500000'

gate: WARN bounded-async-queue: cp3 963 ms is 1.10x cpp (877 ms), watch 1.05x
gate: BIG WARN (fix this): bounded-async-queue: cp3 963 ms is 1.92x js (501 ms), tripwire 1.00x
gate: BIG WARN (fix this): bounded-async-queue: cp3 963 ms is 1.39x java (695 ms), tripwire 1.00x
```
