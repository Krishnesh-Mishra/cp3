---
title: "async-task-churn"
description: "600,000 sequential iterations. Iteration i (0 <= i < 600000) builds one 64-char payload string, computes its sum of char codes, creates exactly one fresh async task capturing..."
---
600,000 sequential iterations. Iteration `i` (`0 <= i < 600000`) builds
one 64-char payload string, computes its sum of char codes, creates
exactly one fresh async task capturing `(i, payload, sumCodes)`, and
the main loop awaits that single task immediately (no retention array),
folds its contribution, and drops the task. Inside the task there are
three resolved-promise awaits in sequence - plus one extra checkpoint
await when `i % 4096 == 0` (147 iterations: `i = 0, 4096, ..., 598016`).
Frame allocation/free per iteration is the measure: a fresh task frame
is created and dropped 600,000 times, timer-free except for the
every-4096th checkpoint. This is the per-iteration fresh-task creation
counterpart to async-fanout's phase 2 (10,000 sequential awaits of
already-resolved values with no fresh task per step), at 60x that
count and with captures.

## Workload (identical in every entry)

Constants: `ITER = 600000`, `MOD = 1000000007`, payload length 64.

Per iteration, in the main loop:

```text
payload[j] = chr(97 + ((i + 7*j) % 26))   for j=0..63   // 64-char string
sumCodes   = sum of the char codes of payload
task       = fresh async task capturing (i, payload, sumCodes)
```

Task body, identical structure everywhere:

```text
await resolved-promise       // checkpoint 1
await resolved-promise       // checkpoint 2
await resolved-promise       // checkpoint 3
if i % 4096 == 0: await resolved-promise   // extra checkpoint, 147 iterations
return i + sumCodes + len(payload)
```

Main-loop fold:

```text
total = 0
for i in 0..599999:
  contribution = await task(i, payload, sumCodes)   // awaited at once, then dropped
  total = (total + contribution) % 1000000007
print total           // exactly one line
```

## Expected output

```text
242898696
```

Derived mechanically by an independent plain-Python loop over the
formulas above (no async machinery):
`total = (total + i + sumCodes(i) + 64) % 1000000007` over
`i=0..599999` gives `242898696`. All five entries print exactly this.

`ITER` stays at 600,000. Standalone verification at the full scale
completed for every present language with exact stdout match; the
slowest entries under the loaded machine are recorded honestly in the
verification table below rather than by scaling the common constant
down.

## Per-language mechanisms (the unavoidable differences)

The payload formula, `sumCodes`, the three checkpoint positions, the
every-4096th extra checkpoint, the contribution, the fold and the
one-line output are identical. Only the spelling of "create one fresh
task, hit three resolved checkpoints, await it" differs, because each
runtime has its own:

- **JavaScript**: one `async function work(i, payload, sumCodes)` call
  per iteration, awaited immediately by the main loop. The resolved
  checkpoint is `await Promise.resolve()` (three times, plus the
  extra one every 4096th). Invoking the async function allocates a
  fresh promise/frame capturing its arguments per iteration.
- **Python**: one `asyncio.Task` per iteration
  (`asyncio.create_task(work(i, payload, sumCodes))`), awaited
  immediately. The checkpoint is `asyncio.sleep(0)` three times (plus
  the extra one every 4096th). `sleep(0)` is a bare event-loop yield,
  not a kernel timer and not an already-resolved promise; it is
  Python's idiomatic resolved-yield equivalent of
  `await Promise.resolve()`, documented here and in the entry rather
  than hidden (the same asymmetry as async-fanout and
  async-frame-capture). Payloads are plain built-in strings/ints (no
  custom class, no `__slots__`).
- **Go**: one goroutine per iteration (`go work(...)` sending its
  contribution on a buffered result channel), received from
  immediately by the main loop. There is no resolved-promise await in
  Go: `runtime.Gosched()` three times (plus the extra one every 4096th)
  is the zero-delay yield checkpoint, and the channel receive is the
  await point - the documented async-equivalent mechanism, with the
  same `Gosched` checkpoint as async-frame-capture.
- **Java**: one virtual-thread task per iteration
  (`Executors.newVirtualThreadPerTaskExecutor()` submit, then
  `future.get()` awaited immediately by the main loop). There is no
  resolved-promise await in Java: `Thread.yield()` three times (plus
  the extra one every 4096th) is the zero-delay yield checkpoint - the
  documented async-equivalent mechanism, with the same
  `Thread.yield()` checkpoint as async-frame-capture.
- **cp3**: one `async function work(i, payload, sumCodes): Promise<i64>`
  call per iteration, awaited immediately at top level. The resolved
  checkpoint is `await Promise.resolve(dummy)` three times (plus the
  extra one every 4096th), where `dummy` is an `i64` variable holding
  0 - the `<i64>` dummy typing that makes the promise a
  `Promise<i64>` instead of the `Promise<number>` a bare `0` literal
  infers (the same dummy-typing pattern as promise-chain's
  `let p: Promise<i64> = Promise.resolve(0)` resolved value; see the
  cp3 notes below). Invoking the async function allocates a fresh
  C++20 coroutine frame capturing `(i, payload, sumCodes)` per
  iteration, which is the frame churn this row measures.

## cp3 notes (exact)

The entry is the natural mirror of the JS entry: an
`async function work(i: i64, payload: string, sumCodes: i64): Promise<i64>`
that awaits `Promise.resolve(dummy)` three times (plus the extra
resolved await when `i % 4096 === 0` and returns
`i + sumCodes + parseTo<i64>(payload.length)`, called and awaited
once per iteration in a top-level `while` loop with no retention
array.

Two native-mode spellings are forced (both verified by building this
entry): `String.fromCharCode` takes `u16` and `charCodeAt` takes
`usize`, so the `i64` codes/indices/length go through
`parseTo<u16>(...)` / `parseTo<usize>(...)` / `parseTo<i64>(...)` - no
implicit numeric conversions in native mode (CP3411 otherwise). And
the resolved dummy is typed `<i64>`: `let dummy: i64 = 0;` followed by
`await Promise.resolve(dummy)` carries `Promise<i64>`, where the
literal spelling `Promise.resolve(0)` infers `Promise<number>` (the
promise-chain entry documents that inference; a bare await of it is
not the typed dummy this row specifies).

## Why cpp / rust / goose sit this row out

Recorded in `runner.py`'s `omit` dict, following the async-fanout and
async-frame-capture precedents:

- **cpp**: `no executor or event loop in the C++ standard library; a
  stdlib-only file would hand-roll a scheduler, and
  thread-per-iteration at 600,000 sequential iterations is a different
  mechanism`. C++20 coroutines are a language feature, but std has no
  executor surface; a stdlib-only file would hand-roll a scheduler
  (measuring the hand-roll), and an OS thread per iteration is a
  different mechanism from a coroutine frame.
- **rust**: `no executor in Rust std; adding tokio/async-std compares
  dependencies, and thread-per-iteration at 600,000 sequential
  iterations is a different mechanism`. Same reasoning: std-only Rust
  would have to hand-roll a scheduler, or add a runtime crate.
- **goose**: `no async/await coroutine surface in the vendored goose
  stdlib; the existing goose async entry (bounded-async-queue) uses
  thread_spawn OS-thread workers with typed queues (6 threads), so
  600,000 sequential fresh OS-thread tasks are a different, infeasible
  mechanism`. Checked in the vendored stdlib
  (`benchmarks/runner/goose/stdlib/`): only a blocking `sleep_ms`, no
  coroutine/async task surface. The one existing goose "async" entry
  (bounded-async-queue) is threaded, with 6 workers.

## Standalone verification

Each present language was built and run once, directly (cp3 via
`cp3c build src/index.cp3` in `cp3/`), at the final `ITER = 600000`.
All five printed exactly `242898696`. Walls below are that single run,
measured on a machine with parallel authoring lanes and the user's own
processes running at the same time (CPU sampled at 100% during the
pass), so the Python and Java walls are load-inflated and are not
quiet-machine medians; the cp3/JS/Go walls show the same inflation in
miniature. Build walls are separate from run walls.

| language | build wall | run wall | exact stdout |
| --- | --- | --- | --- |
| js | - (script) | 1.03 s | yes (`242898696`) |
| go | 2.01 s | 1.65 s | yes (`242898696`) |
| cp3 | 6.83 s | 1.19 s | yes (`242898696`) |
| java | 1.12 s (`javac`) | 41.31 s | yes (`242898696`) |
| python | - (script) | 53.69 s | yes (`242898696`) |

## Run one by hand

From each language's folder:

```bash
# js
node main.mjs

# python
python main.py

# go
go build -o async-task-churn.exe main.go
./async-task-churn.exe

# java
javac -d . Main.java
java Main

# cp3 (in cp3/)
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
.\.cp3\out\index.exe
```

Rerun the row through the suite with
`python benchmarks/runner/run_benchmark.py --only async-task-churn`
and compare the `output` and `match` columns.

## Results

_Updated 2026-12-10T09:31:15 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-task-churn  expected = 242898696 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms   best ms    p95 ms  CV%          vs cp3  RSS MiB  bin KiB
  ----------------------------------------------------------------------------
  cp3         575.7     575.7     575.7    -        baseline    167.3      573
  js          914.6     914.6     914.6    -    1.59x slower     47.9        -
  go         1348.0    1348.0    1348.0    -    2.34x slower     14.5     1752
  java      34717.3   34717.3   34717.3    -   60.30x slower    272.6        2
  python   270465.6  270465.6  270465.6    -  469.79x slower     22.3        -
    +  output verified: 5/5 match oracle '242898696'
```
