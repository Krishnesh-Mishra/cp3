---
title: "actor-ping-pong"
description: "Two actors, ping and pong, exchange one message per round for ROUNDS = 750000 rounds in strict alternation. Ping sends the round index, pong replies with that value plus one,..."
---
Two actors, `ping` and `pong`, exchange one message per round for
`ROUNDS = 750000` rounds in strict alternation. Ping sends the round
index, pong replies with that value plus one, and ping waits for the
reply before sending the next round. Each reply is folded into a
shared accumulator. The measured cost is the per-round handoff between
the two actors (suspend/resume or park/wake, depending on the
language's mechanism), 750,000 times in each direction.

Workload, identical in every entry:

- Constants: `ROUNDS = 750000`, `MOD = 1000000007`.
- Round `r` (`0` to `749999`): ping sends payload `v = r`; pong
  receives `v` and replies `v + 1`; ping receives the reply and folds
  it: `acc = (acc + reply) % MOD`. Ping does not send round `r + 1`
  until the reply to round `r` has been received, so at most one
  message is in flight at any time.
- Mechanism shape: one mutable slot per direction (`toPong`:
  ping -> pong, `toPing`: pong -> ping). The receiver of a slot
  installs the fresh slot for the next round before the sender can
  send again (in the deferred entries: pong replaces `toPong` right
  after awaiting it and before replying; ping replaces `toPing` right
  after awaiting a reply and before sending the next round). In the
  channel/thread entries the send itself cannot complete until the
  receiver is ready, which enforces the same alternation.
- Output: two lines, the fold then the final reply.

Expected stdout (2 lines): `250373033` then `750000`. The final reply
is `749999 + 1 = 750000`; the fold is
`sum(1..750000) mod 1000000007 = 281250375000 mod 1000000007 =
250373033`. Run: `python benchmarks/runner/run_benchmark.py --only
actor-ping-pong` (relpath `compute/actor-ping-pong`).

## Per-language mechanisms (the unavoidable differences)

The constants, alternation, fold and output are identical in all 8
entries. Only the handoff mechanism differs, because the languages
split into single-threaded async runtimes (deferred/future slots),
channel runtimes (Go), and threaded runtimes (one blocking slot pair
per direction):

- **cp3**: `async` ping/pong on the event loop. Each direction is a
  single mutable `Promise.withResolvers<i64>()` record held in a
  module-level `let` (`toPong` / `toPing`), replaced with a fresh
  record per round by the receiver. No array of deferreds is used.
- **JavaScript**: same shape with `Promise.withResolvers()` slots.
- **Python**: same shape with `asyncio` futures as slots
  (`loop.create_future()` fresh per round, `set_result` to send,
  `await` to receive).
- **Go**: two unbuffered channels (`toPong` / `toPing`); pong is a
  goroutine. An unbuffered send rendezvouses with the receive, which
  is the strict-alternation enforcement.
- **Java**: pong runs on a virtual thread; ping is `main`. The slots
  are two `SynchronousQueue<Long>` rendezvous handoffs (the
  channel-pair spelling, like Go's two channels).
- **C++**: two threads (ping = `main`, pong = a `std::thread`); each
  direction is a one-slot rendezvous (mutex + `condition_variable`,
  full flag + value). C++ std has no async runtime, so suspension is
  a thread park on the slot's condition variable.
- **Rust**: same protocol with `std::thread` + `Mutex`/`Condvar`
  slots behind `Arc`; std only, no tokio.
- **Goose**: threads over typed queues. Goose has one queue per
  element type, so the two directions travel on two distinct struct
  types, `Request` (ping -> pong) and `Reply` (pong -> ping), each
  wrapping the `i64` payload - two queues, one per direction. Main
  is the ping actor; a `thread_fn` is the pong actor.

There are no omissions: every language in the compute set has an entry
(`omit` is empty in `runner.py`). C++ and Rust are included via the
threads+condvar spelling (the `bounded-async-queue` precedent for a
threaded handoff workload) rather than omitted as they are for
`async-fanout`, whose timer/event-loop surface genuinely does not
exist in either standard library; here the actors are threads, which
both standard libraries provide.

## cp3 notes (exact)

The entry builds clean with `cp3c build src/index.cp3` and runs to the
expected output; no cp3 diagnostic was hit. Two spelling constraints
shape it, both from the landed surface:

- Each deferred is a single mutable record, not an array element:
  `let toPong = Promise.withResolvers<i64>();`, replaced by assignment
  (`toPong = Promise.withResolvers<i64>();`) each round. An array of
  deferreds is avoided on purpose (elements of a deferred array have
  no usable type on the landed surface).
- The type argument is spelled `<i64>` (the payload really is `i64`
  in this workload, so no dummy payload is needed):
  `Promise.withResolvers<void>()` is rejected with CP3420 ("the
  'void' type is removed; annotate the return as 'undefined'
  instead"), as recorded in the `bounded-async-queue` entry.

## Standalone verification (authoring check)

One direct build+run per language (benchlib build commands, single
run, spawn-inclusive wall time on the authoring machine). All eight
printed exactly `250373033\n750000`:

| language | wall time |
| --- | --- |
| cpp | 8008 ms |
| rust | 623 ms |
| go | 1234 ms |
| java | 795 ms |
| js | 254 ms |
| python | 8241 ms |
| cp3 | 630 ms |
| goose | 806 ms |

Slowest here is ~8.2 s and fastest ~0.25 s, inside the target band at
`ROUNDS = 750000`, so no constant adjustment was needed. (The C++
entry's MinGW `condition_variable` park/wake is the expensive
threaded spelling in this row; Rust's std condvar over the same
protocol measures far cheaper. A resumed re-verification after
authoring matched all eight outputs again under heavy parallel
machine load, with inflated wall times.)

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o actor-ping-pong.exe main.cpp
./actor-ping-pong.exe

# rust (benchlib adds --target x86_64-pc-windows-gnu on machines
# without the MSVC link.exe; shown here for this authoring machine)
rustc -C opt-level=3 --target x86_64-pc-windows-gnu -o actor-ping-pong.exe main.rs
./actor-ping-pong.exe

# go
go build -o actor-ping-pong.exe main.go
./actor-ping-pong.exe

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
goose build -o actor-ping-pong.exe main.goose
./actor-ping-pong.exe
```

## Results

_Updated 2026-12-10T09:33:12 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-ping-pong  expected = 250373033
750000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          260.7    260.7   260.7    -   3.31x faster     43.3        -
  rust        667.3    667.3   667.3    -   1.29x faster      4.7      849
  go          674.2    674.2   674.2    -   1.28x faster      5.9     1751
  goose       696.1    696.1   696.1    -   1.24x faster      4.3       57
  java        740.4    740.4   740.4    -   1.17x faster    104.3        2
  cp3         863.5    863.5   863.5    -       baseline    103.2      566
  cpp        8169.6   8169.6  8169.6    -   9.46x slower      5.1       22
  python     9343.6   9343.6  9343.6    -  10.82x slower     22.5        -
    +  output verified: 8/8 match oracle '250373033\n750000'

gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.29x rust (667 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.28x go (674 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 3.31x js (261 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-ping-pong: cp3 863 ms is 1.17x java (740 ms), tripwire 1.00x
```
