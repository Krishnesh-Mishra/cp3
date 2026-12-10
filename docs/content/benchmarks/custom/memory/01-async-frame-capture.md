---
title: "async-frame-capture"
description: "80,000 concurrent async tasks. Task i (0 <= i < 80000) builds one payload object, suspends twice with the payload live in its frame, then computes a contribution from the..."
---
80,000 concurrent async tasks. Task `i` (`0 <= i < 80000`) builds one
payload object, suspends twice with the payload live in its frame, then
computes a contribution from the payload. All tasks are created first,
joined at once, and folded **by index** (never in completion order) into
one line. The row measures how much resident memory a runtime spends
keeping 80,000 suspended frames - and the payload each one retains -
alive at the same time, plus the wall time to churn them.

## Workload (identical in every entry)

Constants: `FRAMES = 80000`, `MOD = 1000003` (prime), payload array
length 16, payload string length 32.

Payload for task `i` - a plain object/record with exactly these 4 fields
in every language (no `__slots__`, no packed structs):

```text
a    = i
b    = (i * 31) % 1000
arr  = [i, i+1, ..., i+15]                       // 16 elements
s[j] = chr(97 + ((i + 7*j) % 26))  for j=0..31   // 32 lowercase chars
```

Task body, identical structure everywhere:

```text
payload = Payload(i)
await sleep(0)        // first suspension, payload retained in the frame
await sleep(0)        // second suspension, payload retained again
contribution = payload.a + payload.b + sum(payload.arr)
             + sum(charCodes(payload.s))
return contribution
```

Main body: create all 80,000 tasks first, join them all, then fold in
index order:

```text
total = 0
for i in 0..79999:  total = (total * 31 + contribution[i]) % 1000003
print total           // exactly one line
```

## Expected output

```text
795404
```

Derived by an independent plain-Python loop over the formulas above
(no async machinery): e.g. `contribution[0] = 0 + 0 + (0+...+15) +
sum(codes of s) = 3602`, and the sequential fold
`total = (total*31 + contribution[i]) % 1000003` over `i=0..79999`
gives `795404`. All five entries print exactly this.

`FRAMES` stays at 80,000: the RAM-heaviest entry (Python, 80,000
`asyncio` tasks with a plain-object payload each) was checked
standalone first and completes in a few seconds (peak RSS sampled in
the low hundreds of MB), so no common-scale reduction was needed.

## Per-language mechanisms (the unavoidable differences)

The payload fields, generation formulas, the two await points, the
contribution, the index-order fold and the one-line output are
identical. Only the spelling of "create 80,000 tasks, suspend twice,
join all" differs, because each runtime has its own:

- **Python**: one `asyncio.Task` per index (`asyncio.create_task` in a
  list comprehension - all created before the join), joined with
  `asyncio.gather(*tasks)`, which preserves index order.
  `asyncio.sleep(0)` is a bare event-loop yield, not a kernel timer;
  that is Python's idiomatic zero-delay await (same asymmetry as
  async-fanout, stated not hidden). Payloads are plain class instances
  (no `__slots__`).
- **JavaScript**: one async function call per index
  (`Array.from(...).map`-style creation via `Array.from({length}, ...)`),
  joined with `Promise.all`. The zero-delay await is
  `setTimeout(resolve, 0)` - Node's timer, the closest spelling of
  cp3's `sleep(0)`. Invoking an async function runs it synchronously
  to its first await, so every payload exists before any timer fires.
- **Go**: one goroutine per index writing its contribution into an
  indexed slice, joined with a `sync.WaitGroup`. There is no
  `sleep(0)` timer in this shape: `runtime.Gosched()` twice is the
  zero-delay yield, with the payload on the goroutine stack. The
  goroutines park on a start gate that main closes after the launch
  loop (the async-cancellation Go pattern) so launch stagger cannot
  let early tasks finish before all 80,000 exist.
- **Java**: one virtual thread per task
  (`Executors.newVirtualThreadPerTaskExecutor`), parked on a start-gate
  `CountDownLatch` main opens after the submit loop (the async-fanout
  Java pattern). `Thread.yield()` twice is the zero-delay yield.
  Futures are `get()`-joined in index order and folded as they come.
- **cp3**: one async function call per index, pushed into a runtime
  `Promise<i64>[]` array, joined with `Promise.all(promises)` -
  `Promise.all` over a runtime-built array. Invoking an async function
  runs it eagerly to its first `await sleep(0)`, so every payload is
  held in a heap coroutine frame before any task resumes. See below.

## cp3 notes (exact)

The entry is the natural mirror of the JS entry: a `Payload` class, an
`async function work(i): Promise<i64>` that awaits `sleep(0)` twice,
promises pushed into an array in a loop, `await Promise.all(promises)`,
fold over the joined values in index order.

Two native-mode spellings are forced (both verified by building this
entry): `String.fromCharCode` takes `u16` and `charCodeAt` takes
`usize`, so the `i64` codes/indices go through `parseTo<u16>(...)` /
`parseTo<usize>(...)` / `parseTo<i64>(...)` - no implicit numeric
conversions in native mode (CP3411 otherwise).

Unlike the older async-fanout entry (which needed a generated
10,000-element array literal and could not bind the join result),
`Promise.all` over this runtime-built array now builds and its awaited
value binds as a typed array (`values[m]` in the fold compiles and
returns the per-task contributions). Rebuilding that older entry in
the natural spelling is not part of this row.

## Why cpp / rust / goose sit this row out

Recorded in `runner.py`'s `omit` dict, following the async-fanout and
async-cancellation precedents:

- **cpp**: `no timers or event loop in the C++ standard library; a file
  would hand-roll both, and 80,000 concurrent frames would need 80,000
  OS threads`. C++20 coroutines are a language feature, but std has no
  executor/timer surface; a stdlib-only file would hand-roll a
  scheduler (measuring the hand-roll) or spawn 80,000 OS threads.
- **rust**: `no timers or executor in Rust std; adding tokio/async-std
  compares dependencies, and 80,000 concurrent frames would need
  80,000 OS threads in std`. Same reasoning: std-only Rust would have
  to hand-roll a thread pool/scheduler.
- **goose**: `no async/await coroutine surface in the vendored goose
  stdlib; the existing goose async entry (bounded-async-queue) uses
  thread_spawn OS-thread workers with typed queues (6 threads), so
  80,000 concurrent frames are infeasible`. Checked in the vendored
  stdlib (`benchmarks/runner/goose/stdlib/`): only a blocking
  `sleep_ms`, no coroutine/async task surface. The one existing goose
  "async" entry (bounded-async-queue) is threaded, with 6 workers.

## Run one by hand

From each language's folder:

```bash
# python
python main.py

# js
node main.mjs

# go
go build -o async-frame-capture.exe main.go
./async-frame-capture.exe

# java
javac -d . Main.java
java Main

# cp3 (in cp3/)
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
.\.cp3\out\index.exe
```

Rerun the row through the suite with
`python benchmarks/runner/run_benchmark.py --only async-frame-capture`
and compare the `output`, `match` and peak-RSS columns.

## Results

_Updated 2026-12-10T09:43:07 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-frame-capture  expected = 795404 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cp3         380.4    380.4   380.4    -      baseline     80.2      594
  js          532.4    532.4   532.4    -  1.40x slower    289.7        -
  go          806.7    806.7   806.7    -  2.12x slower    693.0     1760
  java       1430.8   1430.8  1430.8    -  3.76x slower    277.4        3
  python     1553.6   1553.6  1553.6    -  4.08x slower    192.7        -
    +  output verified: 5/5 match oracle '795404'
```
