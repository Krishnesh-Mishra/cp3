---
title: "async-task-density"
description: "80,000 concurrent async tasks, all suspended on one shared gate created before any task exists. Task i (0 <= i < 80000) builds a 256-character payload string, sums its char..."
---
80,000 concurrent async tasks, all suspended on **one shared gate**
created before any task exists. Task `i` (`0 <= i < 80000`) builds a
256-character payload string, sums its char codes, then awaits the
gate with the payload, its index and `sumCodes` retained in the
suspended frame. Main holds the gate unresolved for 1500ms while every
task is suspended, then releases it once, joins all tasks, and folds
the contributions as a commutative sum. The row measures the resident
memory a runtime spends keeping 80,000 suspended frames - and the
payload each retains - alive at the same time, sampled externally
while the process is still in the hold.

This is the deliberate contrast to the two neighbouring async rows:
async-fanout joins immediately (fan-out then instant join), and
async-frame-capture suspends each task twice on its own zero-delay
timers before joining by index. Here there is exactly one suspension
point - the shared gate - and the release is a single broadcast.

## Workload (identical in every entry)

Constants: `FRAMES = 80000`, `MOD = 1000000007`, payload string length
256, hold 1500ms. **`FRAMES` stays at 80,000 in all languages**: every
entry was verified standalone at 80,000 (correct output, no
RAM-unsafe entry), so no common-scale reduction was needed; the hold
is 1500ms everywhere regardless.

Payload for task `i` - a plain object/record holding the string, the
index and the precomputed code sum (no `__slots__`, no packed
structs):

```text
s[j]     = chr(97 + ((i + 7*j) % 26))  for j=0..255   // 256 lowercase chars
sumCodes = sum of the char codes of s                 // computed at creation
```

Task body, identical structure everywhere:

```text
payload = Payload(i)          // s and sumCodes built now, before the gate
await gate                    // the one suspension; payload + i + sumCodes retained
return i + sumCodes + len(s)  // contribution, computed after release
```

Main body:

```text
gate = new unresolved gate deferred        // created BEFORE any task
tasks = [work(i, gate) for i in 0..79999]  // all created first; each runs to the gate await
await sleep(0) tick                        // only where a runtime needs one (see below)
await sleep(1500ms)                        // HOLD: all 80,000 tasks suspended
resolve/close gate                         // one broadcast release
values = join all tasks
total = sum(values) % 1000000007           // commutative fold
print len(values)                          // line 1: 80000
print total                                // line 2: the sum
```

The fold is a plain commutative sum modulo `1000000007`, so resume
completion order after the broadcast does not matter (unlike a
hash-style index fold). Every entry prints exactly two lines.

## Expected output

```text
80000
462999973
```

Derived mechanically by an independent plain-Python loop over the
formulas above (no async machinery):

```python
total = 0
for i in range(80000):
    sumCodes = sum(97 + ((i + 7*j) % 26) for j in range(256))
    total = (total + i + sumCodes + 256) % 1000000007
# total == 462999973
```

(e.g. task 0: `sumCodes = 28022`, contribution `0 + 28022 + 256 =
28278`.) All five entries print exactly this pair of lines, and the
runner's `expected` is the two-line string `80000\n462999973`.

## Gate design and the hold (why 1500ms)

The gate is a single deferred created before any task: an
`asyncio.Future`, a `Promise.withResolvers()` promise, a Go channel
closed to broadcast, a Java `CompletableFuture`, and a cp3
`Promise.withResolvers<i64>()` record. Releasing it once wakes every
suspended task - that single broadcast is the mechanism under test.

The 1500ms hold exists for the measurement, not the workload: the
suite runner samples the child process's peak working set externally
while it runs (`benchlib`'s RSS sampler over the kernel
PeakWorkingSetSize). Joining immediately (async-fanout) can finish
before a sample lands in the suspended state; holding every task
suspended for a fixed 1500ms in every language guarantees the peak -
80,000 live frames plus payloads - is resident during the hold and
gets sampled. The hold is not shortened at any scale.

"Every task has actually reached the gate before the hold" is spelled
differently per runtime (see mechanisms below): eager async
invocation (JS, cp3) reaches it during creation, Python gets one
explicit `asyncio.sleep(0)` tick after the creation loop, and Go/Java
wait on an explicit "arrived" signal from every task before the hold
starts. This was confirmed with instrumented temp copies (not in the
final entries): at reduced scale, zero tasks had completed after the
creation tick and still zero after the full 1500ms hold, in Python,
JS and cp3 alike.

## Per-language mechanisms (the unavoidable differences)

The payload formula, `sumCodes`, the single gate await, the
contribution, the commutative fold, the 1500ms hold and the two-line
output are identical. Only the spelling of "create 80,000 tasks,
suspend all on one gate, hold, broadcast-release, join all" differs:

- **Python**: one `asyncio.Task` per index (`asyncio.create_task`),
  each awaiting the one shared `loop.create_future()` gate. Tasks do
  not start until the loop yields, so main runs one `await
  asyncio.sleep(0)` tick after creation (each scheduled task runs to
  its gate await before main resumes), then `await
  asyncio.sleep(1.5)`, then `gate.set_result(None)`. Joined with
  `asyncio.gather`. Payloads are plain class instances (no
  `__slots__`).
- **JavaScript**: one async function call per index
  (`Array.from({length}, ...)`) awaiting the one shared
  `Promise.withResolvers()` promise. Invoking an async function runs
  it synchronously to its first await, so every payload exists and
  every task is suspended on the gate before the `setTimeout(1500)`
  hold even starts; `gate.resolve(0)` then releases all, joined with
  `Promise.all`. No tick needed.
- **Go**: one goroutine per index. A goroutine does not run until
  scheduled, so each goroutine builds its payload, signals an
  "arrived" `sync.WaitGroup`, then blocks receiving on the shared
  gate channel with the payload on its stack. Main waits for all
  80,000 arrivals, sleeps 1500ms, then `close(gate)` - a closed
  channel broadcasts to every receiver - and joins with a second
  `sync.WaitGroup`.
- **Java**: one virtual thread per task
  (`Executors.newVirtualThreadPerTaskExecutor`). Each task builds its
  payload, counts down an "arrived" `CountDownLatch`, then blocks on
  the shared gate `CompletableFuture.get()`. Main awaits the latch,
  `Thread.sleep(1500)`, then `gate.complete(null)`; futures are
  `get()`-joined.
- **cp3**: one async function call per index, pushed into a runtime
  `Promise<i64>[]` array, each awaiting the gate promise passed in
  from the single module-level `Promise.withResolvers<i64>()` record.
  Invoking an async function runs it eagerly to its first await, so
  every payload is held in a heap coroutine frame on the gate before
  the `await sleep(1500)` hold. Main then calls `gate.resolve(0)` and
  joins with `Promise.all(promises)` over the runtime-built array.
  See below.

## cp3 notes (exact)

The entry is the natural mirror of the JS entry: a `Payload` class,
an `async function work(i, gate): Promise<i64>`, promises pushed into
an array in a loop, `await sleep(1500)`, `gate.resolve(0)`,
`await Promise.all(promises)`, commutative fold over the joined
values, two `console.log` lines.

Two native-mode spellings are forced (both verified by building this
entry): `String.fromCharCode` takes `u16` and `charCodeAt` takes
`usize`, so the `i64` codes/indices/length go through `parseTo<u16>`
/ `parseTo<usize>` / `parseTo<i64>` - no implicit numeric conversions
in native mode (CP3411 otherwise). The same CP3411 fires on the
direct field accumulation `this.sumCodes = this.sumCodes + ...`
(read back as `number`), so the constructor accumulates into a typed
`let sumCodes: i64` local and assigns the field once - the sibling
async-frame-capture entry's accumulation spelling.

The gate uses the dummy payload type `i64`: `Promise.withResolvers<
void>()` is rejected with CP3420, so the gate is resolved with `0`
and the value is ignored (`await gate` in `work` discards it).

`Promise.all` over the runtime-built array builds and its awaited
value binds as a typed array (as in async-frame-capture), and
resuming 80,000 continuations queued on the one gate promise
completes through the normal event loop - no stack recursion at
release.

## Why cpp / rust / goose sit this row out

Recorded in `runner.py`'s `omit` dict, following the async-fanout and
async-frame-capture precedents:

- **cpp**: `no timers or event loop in the C++ standard library; a
  file would hand-roll both, and 80,000 concurrent frames would need
  80,000 OS threads`. C++20 coroutines are a language feature, but std
  has no executor/timer surface; a stdlib-only file would hand-roll a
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
go build -o async-task-density.exe main.go
./async-task-density.exe

# java
javac -d . Main.java
java Main

# cp3 (in cp3/)
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
.\.cp3\out\index.exe
```

Rerun the row through the suite with
`python benchmarks/runner/run_benchmark.py --only async-task-density`
and compare the `output`, `match` and peak-RSS columns - the peak is
sampled during the 1500ms hold, with all 80,000 tasks suspended on
the gate.

## Results

_Updated 2026-12-10T09:25:50 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-task-density  expected = 80000
462999973 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3        2508.0   2508.0   2508.0    -       baseline     97.6      600
  js         5702.1   5702.1   5702.1    -   2.27x slower    232.1        -
  java      15262.7  15262.7  15262.7    -   6.09x slower    285.6        3
  go        15306.4  15306.4  15306.4    -   6.10x slower    535.9     1760
  python    72873.2  72873.2  72873.2    -  29.06x slower    126.5        -
    +  output verified: 5/5 match oracle '80000\n462999973'
```
