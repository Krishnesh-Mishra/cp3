---
title: "actor-mailbox"
description: "Simulate 2,000 logical actors, each with its own bounded queue of capacity 128, over 3,000,000 generated messages. No standard library used here has an actor primitive (no..."
---
Simulate 2,000 logical actors, each with its own bounded queue of
capacity 128, over 3,000,000 generated messages. No standard library used
here has an actor primitive (no mailboxes, supervision, or actor
scheduler), so the per-actor queues are hand-rolled in every entry out of
plain arrays/lists plus a head index per actor, and the whole workload
runs sequentially in one thread / one coroutine. See the simulation
honesty note below - this row measures generator + routing + bounded
queue throughput, not concurrent actors.

Workload, identical in every entry:

- Constants: `ACTORS = 2000`, `CAP = 128` (per-actor queue capacity),
  `MSGS = 3000000`, `DRAIN_PER_PASS = 64`.
- Generator (xorshift32, identical everywhere): state starts at seed
  `2654435769`; each step is
  `state ^= state << 13; state ^= state >> 17; state ^= state << 5`,
  taken modulo 2^32. Exactly one draw per message, used only for routing:
  `target = next() % ACTORS`. The message value is computed from the
  message index: `value = (msg * 31 + 7) % 10007` (`msg` is 0-based).
- Phase 1 (sequential fill): for `msg` in `0..MSGS-1`, enqueue `value` on
  the target actor's queue if its current length (queued count minus
  head index) is below `CAP`; otherwise count one `overflow`.
- Phase 2 (drain): repeatedly pass over the actors in index order. Each
  pass drains up to 64 items per actor from the head of its queue
  (FIFO, via the head index), folding every drained value into `sum`.
  A pass that drains nothing ends the loop. Entries in async languages
  await a zero-delay sleep between passes (`await sleep(0)` in cp3,
  `setTimeout(..., 0)` in JavaScript, `asyncio.sleep(0)` in Python);
  the other entries run the same pass loop plainly.
- Output: three lines - drained count, value sum, overflow count.

Expected stdout (3 lines):

```
256000
1280214994
2744000
```

Derivation: with these constants every actor's queue fills to capacity
(verified by simulating the specified generator and routing directly),
so `drained = 2000 * 128 = 256000`,
`overflow = 3000000 - 256000 = 2744000`, and the sum of the drained
values in pass/index/FIFO order is `1280214994`. The expected output was
derived that way first and then matched exactly by all eight entries.
Run: `python benchmarks/runner/run_benchmark.py --only actor-mailbox`

## Simulation honesty note

This is a *simulation* of logical actors, not concurrent actors:

- There are no actor threads, fibers, tasks, or processes anywhere.
  Phase 1 runs to completion in one sequential loop before phase 2
  starts; nothing is sent between concurrent entities, and there is no
  isolation, supervision, or scheduling to measure.
- The async yields do not change that: in cp3/JavaScript/Python the
  single drain loop awaits a zero-delay sleep between passes. Because
  `CAP = 128` and each pass drains up to 64 per actor, exactly one such
  yield happens between the two productive passes (the third pass drains
  nothing and exits). It models "actors make progress in rounds" as a
  loop shape only.
- What is actually compared across languages is the identical
  deterministic work: 3,000,000 xorshift32 draws, routing, bounded
  appends (256,000 kept, the rest overflow), and 256,000 head-index
  drains folded into a sum.

## The generator spelling is language-specific, the sequence is not

The xorshift32 bit pattern is identical in all eight entries; only the
spelling of "keep 32 bits" differs:

- C++, Rust, Go: an unsigned 32-bit state (`uint32_t` / `u32` / `uint32`)
  wraps modulo 2^32 on each shift/xor.
- Java, Python, cp3, Goose: a 64-bit signed state holding the unsigned
  value, masked with `4294967295` after each step (the values stay
  non-negative, so the right shift is the logical shift).
- JavaScript: bitwise operators are signed 32-bit, so the state is
  normalised with `>>> 0` after each step; the bit pattern, and hence
  the routing sequence, is the same as in every other entry.

## Per-language mechanisms (the unavoidable differences)

The constants, generation, routing, drain order, fold and output are
identical in all 8 entries. Only the queue container spelling differs:

- C++: `std::vector<std::vector<long long>>` queues plus a `heads` vector.
- Rust: `Vec<Vec<i64>>` queues plus a `heads` vector.
- Go: `[][]int64` queues (each preallocated to `CAP`) plus a `heads` slice;
  the drain is a plain loop in one goroutine, no channel is used.
- Java: `ArrayList<Long>[]` queues plus a `long[]` of heads (the generic
  array creation is unchecked, hence the `@SuppressWarnings`).
- JavaScript: an array of 2000 plain arrays plus a `heads` array, in a
  top-level async body; `await` of a zero-delay timer between passes.
- Python: plain lists of lists plus a `heads` list (no custom objects),
  inside one `asyncio` coroutine; `await asyncio.sleep(0)` between passes.
- cp3: `i64[][]` array queues, with explicit `heads` and `lens` arrays;
  the queue length is `lens[target] - heads[target]`. The drain is the
  top-level async body awaiting `sleep(0)` between passes - no
  `Promise.all` is needed, because the passes are sequential by design,
  and the entry builds and runs with `cp3c build src/index.cp3` exactly
  as written (no cp3 diagnostic was hit).
- Goose (forced deviation): each actor is an `Actor` struct
  `{head, q}` in one `Actor[>..]` pool, where `q` is a bounded
  `i64[..128]` array sized to `CAP` (the same bounded-field spelling as
  the graph-adj-list entry's `i64[..8]` adjacency). A resizable queue
  field does not work in a pool element - goose rejects it verbatim with
  `resizable field q of struct Actor must be the final field` when the
  field is not last, and with `array elements may not be resizable:
  Actor` once reordered - so the bounded field is used; the
  length-below-`CAP` check before every push means the bound is never
  exceeded. Goose has no async yield between passes, so its drain is a
  plain loop.

There are no omissions: every language in the compute set has an entry
(`omit` is empty in `runner.py`), even though none of them has a stdlib
actor primitive - that absence is the point of the row, and the README
states the simulation plainly rather than hiding it.

## Standalone verification (authoring check)

One direct build+run per language (benchlib build commands, single timed
run, spawn-inclusive wall time on the authoring machine). All eight
printed exactly `256000\n1280214994\n2744000` (line endings normalised
for the comparison):

| language | wall time |
| --- | --- |
| cpp | 252 ms |
| rust | 292 ms |
| go | 224 ms |
| java | 415 ms |
| js | 467 ms |
| python | 3936 ms |
| cp3 | 470 ms |
| goose | 263 ms |

All runs are in the target band at the constants above (slowest Python
well under ~20 s/run, fastest well over 100 ms), so no constant
adjustment was needed. Rust was built with benchlib's GNU-target
fallback (`--target x86_64-pc-windows-gnu`), which the runner selects
automatically on this machine because the MSVC `link.exe` is absent.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o actor-mailbox.exe main.cpp
./actor-mailbox.exe

# rust
rustc -C opt-level=3 -o actor-mailbox.exe main.rs
./actor-mailbox.exe

# go
go build -o actor-mailbox.exe main.go
./actor-mailbox.exe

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
goose build -o actor-mailbox.exe main.goose
./actor-mailbox.exe
```

## Results

_Updated 2026-12-10T09:32:37 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-mailbox  expected = 256000
1280214994
2744000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         64.67    64.67   64.67    -  5.63x faster      7.8       21
  goose       86.16    86.16   86.16    -  4.23x faster      6.3       57
  rust        116.7    116.7   116.7    -  3.12x faster      3.6      840
  java        149.9    149.9   149.9    -  2.43x faster     48.8        1
  js          180.3    180.3   180.3    -  2.02x faster     60.7        -
  go          210.1    210.1   210.1    -  1.73x faster      8.1     1755
  cp3         364.0    364.0   364.0    -      baseline      9.9      563
  python     1978.8   1978.8  1978.8    -  5.44x slower     33.5        -
    +  output verified: 8/8 match oracle '256000\n1280214994\n2744000'

gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 5.63x cpp (65 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 3.12x rust (117 ms), tripwire 1.20x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 1.73x go (210 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 2.02x js (180 ms), tripwire 1.00x
gate: BIG WARN (fix this): actor-mailbox: cp3 364 ms is 2.43x java (150 ms), tripwire 1.00x
```
