---
title: "recursive-task-spawn"
description: "An async task tree: every node yields once, then (below the leaf level) spawns its children as concurrent tasks, awaits all of them, and folds their results with its own..."
---
An async task tree: every node yields once, then (below the leaf level)
spawns its children as concurrent tasks, awaits all of them, and folds
their results with its own contribution. A second phase runs the same
tree with a cooperative cancellation token already set, which
deterministically stops the root from spawning anything.

## Workload

Constants (identical in every entry):

```text
FANOUT = 3
DEPTH  = 10
MOD    = 1000000007
```

Levels `0..10`, for a total of `3^0 + 3^1 + ... + 3^10 = 88,573` nodes.
The root is `node(0, 0)`. The children of `node(depth, index)` are
`node(depth+1, index*FANOUT + k + 1)` for `k = 0, 1, 2`, so every node
has a unique index derived only from its parent.

Task structure (identical in every entry):

```text
node(depth, index):
    await sleep(0) yield first          // checkpoint, before anything else
    if cancelled: return 0              // cooperative token
    own = (index * 31 + depth) % MOD
    if depth == DEPTH: return own
    spawn FANOUT child tasks concurrently, await all of them
    return (own + sum(children)) % MOD
```

Folding modulo the prime `MOD` at every node keeps every intermediate
inside 64 bits (`own` is at most about 2.8M for the largest index, and a
parent adds at most `3 * MOD` before reducing), so no language's integer
width can diverge the result.

Two phases, run in order in one process, print both results:

- **Phase A:** the token is clear; `await node(0, 0)` builds and folds
  the whole 88,573-node tree.
- **Phase B:** the shared boolean token is set *before* the root task
  starts. The root yields once, sees the token, returns `0` and spawns
  nothing - so phase B deterministically visits only the root.

## Expected stdout

Exactly 2 lines:

```text
phaseA=599700820
phaseB=0
```

Derivation: `phaseB` is `0` by construction (the cancelled root returns
`0` without contributing its own term). `phaseA` is the fold above over
the whole tree; it was re-derived independently with a plain
synchronous recursion over the same tree shape, indexing and fold
(88,573 calls, no scheduler involved), which gives `599700820`. The
runner's `expected` is the exact two-line string above.

### Why phase B is designed this way

Setting the token before the root starts is the honest deterministic
design. A mid-flight cancellation - set the token N milliseconds in, or
after some number of nodes have run - would stop at a different node in
every runtime (task scheduling, timer granularity and launch stagger
all differ), so no cross-language expected value would be reproducible.
With the token set up front, every entry provably visits exactly one
node in phase B, in every runtime, every run. What phase B measures is
therefore the yield-plus-token-check path on a single task, not a race;
phase A is the tree-spawn workload.

### Why these constants

`FANOUT=3, DEPTH=10` were kept as specified: standalone verification
put the slowest entry (Python, about 2.3 s per run) far under the
~20 s/run ceiling, and every entry is far above noise scale (the
fastest, Go, is about 0.16 s per run warm). No adjustment was needed in
either direction.

## Per-language mechanisms

The tree shape, indexing, checkpoint position, fold and output are
identical everywhere. The unavoidable differences are the zero-delay
yield primitive and the spawn/join primitive, which are each language's
idiomatic async surface (the async-fanout precedent); they are stated
here rather than hidden:

- **js**: `await sleep(0)` is a real `setTimeout(..., 0)` timer (Node
  clamps it to ~1 ms). Children are spawned by calling the async
  `node(...)` function into a plain array and joined with `Promise.all`;
  invoking an async function runs it to its first await, so all three
  child timers are registered before any of them fires.
- **python**: `await asyncio.sleep(0)` is a bare event-loop yield, not
  a kernel timer, so Python does not pay timer-wheel costs the way the
  JS and cp3 entries do. Children are explicit `asyncio.create_task`
  spawns joined with `asyncio.gather`. The token is a plain module
  boolean read at the yield point.
- **go**: one goroutine per node, joined by a per-node `sync.WaitGroup`
  with a buffered result channel (the async-fanout Go pattern; there
  are no timers). `runtime.Gosched()` is the cooperative yield in the
  same checkpoint position. The token is an `atomic.Bool`.
- **java**: one virtual thread per node (`newVirtualThreadPerTaskExecutor`,
  the async-fanout Java pattern), submitted as `Future`s and joined in
  order. `Thread.yield()` is the yield in the same checkpoint position.
  The token is an `AtomicBoolean`.
- **cp3**: `await sleep(0)`, which creates a real timer per call (the
  async-fanout behaviour), then a runtime `Promise<i64>[]` array built
  in a loop and joined with `Promise.all`. The token is a plain `bool`
  (native mode's spelling) read at the await point. The `Promise.all`
  result is summed over the fixed `FANOUT` bound rather than
  `values.length`, which is a `usize` in native mode. This entry is the
  natural recursive-async spelling; it builds and runs as written.

The cancellation mechanism is the same cooperative boolean token in
**all** entries by design: it is the workload's definition, not a
per-language native abort surface. No entry attempts `AbortController`
or any other native cancellation primitive - a native abort would need
mid-flight delivery, which is exactly the non-reproducible design
rejected above.

## Why cpp / rust / goose sit this row out

Recorded in `runner.py`'s `omit` dict, following the async-fanout and
async-cancellation precedents:

- **cpp**: `no timers or executor in the C++ standard library; a file would hand-roll both, and std::thread per task is infeasible at 88,573 tasks`.
  A stdlib-only C++ entry would have to hand-roll an event loop and
  task scheduler, or spawn 88,573 OS threads. Either measures the
  hand-roll, not a stdlib async surface.
- **rust**: `no timers or executor in Rust std; adding tokio/async-std compares dependencies, and std::thread per task is infeasible at 88,573 tasks`.
  Same shape as C++ (`std` has no executor or timer); tokio was ruled
  out by the stdlib-only rule.
- **goose**: `vendored stdlib has only blocking os.sleep_ms, no timer scheduler or lightweight tasks; thread-per-task at 88,573 nodes is infeasible`.
  The vendored Goose stdlib exposes `sleep_ms` as a blocking call and
  has OS threads but no lightweight tasks or timer scheduler; a
  sequential cooperative loop would not be 88,573 concurrent tasks at
  all.

Go goroutines and Java virtual threads are the lightweight-task
surfaces that make this row runnable stdlib-only, which is why they
participate.

## Run one by hand

From each language's folder:

```bash
# go
go build -o recursive-task-spawn.exe main.go
./recursive-task-spawn.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java Main

# cp3 (in the cp3 folder)
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

Rerun the row through the suite and compare the `output` and `match`
columns; the expected value in `runner.py` is the two-line output above.

## Results

_Updated 2026-12-10T09:34:01 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * recursive-task-spawn  expected = phaseA=599700820
phaseB=0 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cp3         289.3    289.3   289.3    -      baseline     62.4      574
  js          388.7    388.7   388.7    -  1.34x slower    167.3        -
  go          400.1    400.1   400.1    -  1.38x slower    254.5     1769
  java        458.5    458.5   458.5    -  1.58x slower    297.5        3
  python     1190.7   1190.7  1190.7    -  4.12x slower    150.6        -
    +  output verified: 5/5 match oracle 'phaseA=599700820\nphaseB=0'
```
