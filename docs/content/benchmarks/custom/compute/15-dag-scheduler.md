---
title: "dag-scheduler"
description: "After all waves, the result is folded by index (so wave execution order cannot affect it): total = sum(val[i]) % MOD and xorfold = val[0] ^ val[1] ^ ... ^ val[TASKS-1]."
---
`TASKS = 250,000` tasks indexed `0..TASKS-1` are scheduled by Kahn's
algorithm. The scheduler computes each task's unresolved-dependency count,
repeatedly takes the ready wave (count `0`, not yet run), executes the whole
wave concurrently, and only then decrements the counts of finished tasks'
dependents. Task `i` computes

```text
val[i] = ((i + 1) + sum(val[dep] for dep in deps(i))) % MOD,  MOD = 1,000,000,007
```

After all waves, the result is folded **by index** (so wave execution order
cannot affect it): `total = sum(val[i]) % MOD` and
`xor_fold = val[0] ^ val[1] ^ ... ^ val[TASKS-1]`.

## Workload (identical in every entry)

- Constants: `TASKS = 250000`, `MOD = 1000000007`.
- Dependencies of task `i` (identical, deduplicated, only indices `< i`):
  - `i = 0`: no deps;
  - `i = 1`: `{0}`;
  - `i >= 1`: the deduplicated set `{i-1, floor(i/2), (31*i + 17) % i}`.
    Duplicate candidates collapse to one dependency, e.g. `i = 2` gives
    candidates `1, 1, 1` so `deps(2) = {1}`; `i = 3` gives `2, 1, 2` so
    `deps(3) = {2, 1}`; `i = 4` gives `{3, 2, 1}`.
- Generation: `deps[i]` per task, `remaining[i] = len(deps[i])`, and a
  `dependents[d]` adjacency built in increasing `i` order (each entry of
  `dependents[d]` is a task that depends on `d`).
- Scheduling: `ready` = tasks with `remaining == 0`; execute the wave
  concurrently (one task per wave member, joined at a barrier); for each
  finished task decrement every dependent's `remaining`, collecting those
  that reach `0` as the next wave; repeat until no wave remains.
- Output structure: two lines, `total` then `xor_fold`.

Every intermediate in the `val` computation is `(i+1)` plus at most three
values below `MOD`, i.e. below `3,000,250,018`, so the modulo is applied to
a small non-negative integer that is exact in JS `number`, Python `int`,
Java/Go `int`/`long` and cp3 `i64` alike, with no overflow divergence.

## Expected output

```
884640088
276470458
```

### Derivation (independent of any scheduler)

Sequential-by-index evaluation is a valid topological order here because
every dependency of `i` is `< i`, so an oracle that ignores waves entirely
computes the same `val` array. Small-N hand check:

| i | deps(i) | val[i] |
| --- | --- | --- |
| 0 | \{} | 1 |
| 1 | \{0} | 2 + 1 = 3 |
| 2 | \{1} | 3 + 3 = 6 |
| 3 | \{2, 1} | 4 + 6 + 3 = 13 |
| 4 | \{3, 2, 1} | 5 + 13 + 6 + 3 = 27 |

For `N = 5`: `total = 1+3+6+13+27 = 50` and
`xor_fold = 1^3^6^13^27 = 18`. Extending the same sequential recurrence to
`N = 250000` (recomputed independently of the wave entries while authoring)
gives `total = 884640088` and `xor_fold = 276470458`, the expected output
above. All entries reproduced it exactly.

### Wave sizes: every wave has exactly one task

Because task `i` always depends on `i-1`, its depth is at least
`depth[i-1] + 1`, so the Kahn waves are 250,000 waves of size 1 (counted
directly from the dependency graph while authoring). This is stated plainly
rather than hidden: the per-wave `Promise.all` / `asyncio.gather` /
goroutine / virtual-thread join joins a single task each wave, so the row
measures per-wave task creation, joining and wave bookkeeping at 250,000
waves - not parallel speedup. The result is unaffected either way: deps
come only from earlier waves and the fold runs by index after all waves.

## Per-language mechanisms

The constants, generation, dedupe, wave loop, formula, fold and output are
identical in all five entries; only the wave-execution primitive differs,
because it is each runtime's own task surface:

- **JavaScript**: `async function run(i)` (starting with a
  `Promise.resolve()` yield so every wave task is created before any of
  them computes), joined per wave with `Promise.all(wave.map(...))`.
- **Python**: `asyncio.gather(*(run(i) for i in wave))` - one asyncio task
  per wave member. Plain lists/dicts only, no `__slots__`.
- **Go**: one goroutine per wave task, joined with a `sync.WaitGroup`. Wave
  tasks read only earlier-wave `val` slots and write their own, so there is
  no data race.
- **Java**: one virtual-thread task per wave member on a
  `newVirtualThreadPerTaskExecutor()` (Java 21, as in async-fanout); all
  wave tasks are submitted before any `Future.get()`, and `get()` provides
  the happens-before edge to the next wave.
- **cp3**: `async function runTask(i): Promise<i64>` joined per wave with
  `await Promise.all(promises)` where `promises` is a runtime-built
  `Promise<i64>[]` - the natural spelling, no array-literal workaround (see
  the cp3 notes below). Deps/dependents are `i64[][]`, the nested-array
  spelling of the graph-bfs entry.

A plain sequential loop over a wave would not be equivalent and is used
nowhere: every entry creates the wave's tasks first and joins them at the
barrier before decrementing dependents.

## Omissions

- **cpp**: no async task runtime in the C++ standard library. A wave
  executor would hand-roll threads/an event loop, and `std::thread` per
  wave task is an OS thread per task, not the lightweight task surface this
  row measures. Omitted per the async-fanout precedent.
- **rust**: no async executor in Rust `std`; adding tokio/async-std would
  compare a dependency stack. Omitted per the async-fanout precedent.
- **goose**: the vendored goose stdlib has `thread_spawn` over typed queues
  but no async task/`Promise` surface and no shared mutable state across
  threads, so per-wave execution would be one thread spawn plus a queue
  round trip per task - not the async task surface this row measures.

## cp3 notes

The natural spelling works as written: `cp3c build src/index.cp3` (repo
convention `build/windows-release/bin/cp3c.exe`) builds clean and the
result prints exactly the expected two lines - no diagnostic, adaptation
or generated literal was needed. In particular, `Promise.all` over the
runtime-built `Promise<i64>[]` array is accepted (the same spelling the
async-cancellation entry uses, and unlike the older async-fanout entry,
which needed a generated 10,000-element literal).

## Standalone verification (authoring check)

One direct build+run per language, single run, spawn-inclusive run wall
time on the authoring machine. All five printed exactly
`884640088\n276470458`:

| language | run wall time |
| --- | --- |
| js | 681 ms |
| go | 1,794 ms |
| java | 2,057 ms |
| cp3 | 3,717 ms |
| python | 7,731 ms |

Builds are excluded from the table: the Go build took 2.3 s, the Java
compile 1.2 s, and the first cp3 build in the case folder about 70 s.
The slowest run (Python, 7.7 s - one `asyncio.gather` task creation per
wave) is under the ~20 s/run adjustment guide, and the fastest (JS,
0.68 s) is well above noise scale, so `TASKS` stays 250,000 in every entry
with no adjustment.

## Run one by hand

From each language's folder:

```bash
# go
go build -o dag-scheduler.exe main.go
./dag-scheduler.exe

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
```

Rerun the row through the suite with `python
benchmarks/runner/run_benchmark.py --only dag-scheduler --reps 3` and
compare the `output` and `match` columns.

## Results

_Updated 2026-12-10T09:34:25 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * dag-scheduler  expected = 884640088
276470458 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  js          377.9    377.9   377.9    -   1.44x faster    278.0        -
  go          517.0    517.0   517.0    -   1.06x faster     55.7     1761
  cp3         545.5    545.5   545.5    -       baseline    123.6      592
  java       1377.7   1377.7  1377.7    -   2.53x slower    245.0        3
  python     7214.0   7214.0  7214.0    -  13.22x slower    110.1        -
    +  output verified: 5/5 match oracle '884640088\n276470458'

gate: BIG WARN (fix this): dag-scheduler: cp3 545 ms is 1.06x go (517 ms), tripwire 1.00x
gate: BIG WARN (fix this): dag-scheduler: cp3 545 ms is 1.44x js (378 ms), tripwire 1.00x
```
