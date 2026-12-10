---
title: "actor-broadcast"
description: "Broadcast one shared immutable 1024-character payload sequentially to SUBS async subscribers, BROADCASTS times. Every subscriber is an async handler capturing its own index s;..."
---
Broadcast one shared immutable 1024-character payload sequentially to
`SUBS` async subscribers, `BROADCASTS` times. Every subscriber is an
async handler capturing its own index `s`; each invocation awaits a
resolved yield, hashes the whole payload, and folds the hash plus `s`
into one shared total.

## How this differs from callback-emitter

`compute/callback-emitter` measures **synchronous** dispatch: 20,000
listeners registered across 4 event codes (`k % 4`), then 1,000 rounds
emitting codes `0..3` with a small integer payload `r` - 20,000,000
synchronous listener calls folding `(payload + k) % 65521`, with no
event loop involved. This case is the async counterpart with a
different payload shape:

- **Async handlers**: every invocation is an `await` of an async
  subscriber that itself awaits a resolved yield (`asyncio.sleep(0)`
  in Python, `Promise.resolve()` in JS/cp3, a goroutine/virtual-thread
  join in Go/Java, a queue wait on the worker thread in Goose), so the
  cost measured is async dispatch plus the handler work, never a plain
  synchronous callback call.
- **One shared string payload**: a single generated 1024-character
  string is passed by reference/value to every subscriber on every
  broadcast - there are no per-code listener lists and no integer
  event payloads.
- **Broadcast, not emit-by-code**: the loop is `for b, for s: await
  subscribers` over a flat subscriber array, in index order.
- **Per-invocation work is a payload hash**: each handler scans all
  1024 codes (below), where callback-emitter's listeners only fold the
  small integer payload and their captured `k`.

## Workload, identical in every entry

- Constants: `SUBS = 2000`, `BROADCASTS = 15`, `PAYLOAD_LEN = 1024`,
  modulus `MOD = 1000000007`.
- Payload (generated once, shared, never mutated): character `i`
  (`0 <= i < 1024`) has code `32 + ((i * 37) % 95)` - printable ASCII
  (`32..126`) only, so UTF-16 code units and bytes agree in every
  language.
- Subscribers: `makeSubscriber(s)` for `s` in `0..1999` returns an
  async handler capturing `s`.
- Broadcast loop (sequential): for `b` in `0..14`, for `s` in
  `0..1999`, in order: `await subscribers`.
- Handler body: await a resolved yield; compute
  `h = 0; for each code c of payload: h = (h * 31 + c) % MOD`; fold
  `total = (total * 31 + h + s) % MOD`; increment the invocation count.
  The fold is sequential, so the total matches only if the broadcast
  order and the per-subscriber capture are correct.
- Output (2 lines): the invocation count, then the total.

### Constant adjustment (documented)

The originally specified `SUBS = 2000`, `BROADCASTS = 300` (600,000
invocations) does not fit the ~20 s/run budget for the slowest entry:
in Python, hashing the 1024-character payload 1,000 times measured
~0.43 s standalone, so 600,000 full-payload hashes extrapolate to
~258 s of hashing alone. `BROADCASTS` was therefore reduced commonly
from 300 to 15 (30,000 invocations) in every entry; `SUBS` stays 2000.
At these constants the standalone authoring runs below measured
Python at 10459 ms (the slowest entry, under the ~20 s bound) and the
fastest entry (Goose) at 447 ms, so no entry is noise-fast (\<100 ms).

Expected stdout (2 lines):

```
30000
540893951
```

The payload hash alone is `594189230`. Re-derived independently of
every entry (plain integer loop over the generated codes, then the
sequential fold): invocations `30000`, total `540893951` - the value
in `runner.py`.

Run: `python benchmarks/runner/run_benchmark.py --only actor-broadcast`

## Per-language mechanisms (the unavoidable differences)

The constants, payload generation, hash, fold, order and output are
identical in all 6 entries. Only the spelling of "an async handler"
differs:

- **JavaScript**: async arrow closures stored in an array;
  `await Promise.resolve()` is the resolved-yield point (a microtask,
  not a `setTimeout` timer - a timer per invocation would measure the
  timer wheel, not dispatch).
- **Python**: `async def` closures capturing `s`; `await
  asyncio.sleep(0)` is a bare event-loop yield, not a kernel timer,
  matching the async-fanout Python note.
- **cp3**: async closures in a typed
  `((payload: string) => Promise<undefined>)[]` array built by a
  factory function, mirroring callback-emitter's cp3 closure array;
  `await Promise.resolve()` is the resolved yield (the async-fanout
  phase-2 spelling - cp3 `sleep(0)` would create a real timer per
  invocation). Payload codes are read with `charCodeAt(parseTo<usize>(i))`
  converted by `parseTo<i64>`, and built with
  `String.fromCharCode(parseTo<u16>(...))`. Builds clean with
  `cp3c build src/index.cp3`; no diagnostic was hit.
- **Go**: Go has no async functions. Each subscriber is a
  `func(string)` closure capturing `s` and pointers to the shared
  counters (the callback-emitter Go spelling); each broadcast
  invocation runs it on its own goroutine and the main goroutine
  receives from a `done` channel before the next invocation - the
  sequential await-equivalent from the async-fanout Go entry.
- **Java**: Java has no async functions. Each subscriber is a lambda
  capturing its `id` plus shared `Cell` totals (lambdas capture only
  effectively-final values); each broadcast invocation runs it on its
  own virtual thread (`newVirtualThreadPerTaskExecutor`, the
  async-fanout Java spelling) and the main thread `Future.get()`s it
  before the next invocation.
- **Goose** (forced deviation): Goose has no closures and no async
  functions. A subscriber is a `Subscriber {id}` struct in one shared
  array (`id` is the captured index), and the payload is one shared
  `i64` array of the same ASCII codes instead of a string value - the
  codes spelling the other Goose string entries use. The await
  equivalent is one long-lived handler thread (the
  bounded-async-queue Goose spelling): main queues the next
  subscriber, the worker hashes there and queues the hash back, and
  main blocks on the result queue before the next invocation; a
  `Subscriber{id: -1}` sentinel stops the worker. A thread per
  invocation was tried first and measured 239482 ms standalone for
  these 30,000 invocations, so the single reused worker is the thread
  equivalent used.

## Why cpp/rust sit this row out

Neither the C++ standard library nor Rust `std` has a timer, event
loop or executor surface: there is no async runtime to await a
handler on without hand-rolling one (C++) or adding a runtime crate
(tokio, async-std - Rust). This mirrors the async-fanout precedent
exactly: the runner's `omit` map records both reasons and every
remaining language is still gated.

## Standalone verification (authoring check)

One direct build+run per language (benchlib build commands for the
compiled entries, single run, spawn-inclusive run wall time on the
authoring machine; build time excluded). All six printed exactly
`30000\n540893951`:

| language | run wall time |
| --- | --- |
| python | 10459 ms |
| cp3 | 3455 ms |
| go | 1058 ms |
| java | 834 ms |
| js | 546 ms |
| goose | 447 ms |

## Run one by hand

From each language's folder:

```bash
# go
go build -o actor-broadcast.exe main.go
./actor-broadcast.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java -cp . Main

# cp3 (from this case's cp3/ folder; cp3c path per repo convention)
cp3c build src/index.cp3
./.cp3/out/index.exe

# goose (vendored binary lives in benchmarks/runner/goose/)
goose build -o actor-broadcast.exe main.goose
./actor-broadcast.exe
```

## Results

_Updated 2026-12-10T09:33:31 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * actor-broadcast  expected = 30000
540893951 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  go          407.1    407.1   407.1    -  1.06x faster      7.5     1754
  cp3         431.3    431.3   431.3    -      baseline     10.9      580
  js          557.9    557.9   557.9    -  1.29x slower     43.7        -
  goose       558.4    558.4   558.4    -  1.29x slower      4.4       58
  java        575.7    575.7   575.7    -  1.33x slower     63.3        3
  python     3124.0   3124.0  3124.0    -  7.24x slower     23.1        -
    +  output verified: 6/6 match oracle '30000\n540893951'

gate: BIG WARN (fix this): actor-broadcast: cp3 431 ms is 1.06x go (407 ms), tripwire 1.00x
```
