---
title: "timer-density"
description: "The workload measures timer scheduling overhead, not timer firing latency: every entry registers the same dense batch of timers in one synchronous loop, cancels every third..."
---
The workload measures timer *scheduling* overhead, not timer firing latency:
every entry registers the same dense batch of timers in one synchronous loop,
cancels every third timer in the same iteration that created it, and only
then waits ("drains") until every surviving timer has fired.

| Constant | Value |
| --- | --- |
| `N` | 200,000 timers, indexed `n = 0 .. 199,999` |
| delay of timer `n` | `300 + ((n * 7919) % 200)` ms, i.e. 300-499 ms |
| cancel rule | cancel timer `n` immediately after registering it, iff `n % 3 == 0` |
| output | one line, `fired=<count> sum=<sum of n over fired timers>` |

The 300 ms minimum delay is what makes the workload race-free in every
language: registration plus the immediate cancel happen inside a single loop
iteration (microseconds), so the cancel always lands long before the timer
could fire, on any scheduler, however slow the registration loop itself is.

## Expected output

```
fired=133333 sum=13333266667
```

Derivation (independent of any scheduler): 66,667 of the 200,000 indices are
multiples of 3 (`0, 3, ..., 199,998`) and are cancelled, leaving
200,000 - 66,667 = 133,333 fired timers. Their indices sum to
`sum(0..199,999) - 3*sum(0..66,666) = 19,999,900,000 - 6,666,633,333 =
13,333,266,667`.

Every entry uses these identical constants, this cancel rule and this exact
output line. There is no per-language tuning.

## Mechanism differences (stated, not hidden)

The primitives are each language's idiomatic stdlib timer surface, and they
are not the same mechanism:

- **JavaScript:** `setTimeout` / `clearTimeout` on Node's single-threaded
  event loop. Callbacks run serially, in timer order, after the synchronous
  registration loop yields.
- **cp3:** `setTimeout` / `clearTimeout` / `sleep` are core builtins on
  cp3's own event loop (no import). Callbacks run serially on that loop; the
  drain waits by polling the fired counter with `await sleep(1)`.
- **Python:** `asyncio`'s `loop.call_later()` arms a `TimerHandle` on the
  event loop's timer heap and `handle.cancel()` retracts it. The callback
  receives `n` as an argument, so no loop variable is captured. Single
  loop thread, like JS/cp3.
- **Go:** `time.AfterFunc()` arms one runtime timer per call and
  `Timer.Stop()` retracts it; a fired callback runs on its own goroutine.
  The drain is a `sync.WaitGroup` (one count per timer, released by the
  callback when fired or by the registering goroutine after a successful
  `Stop()`), and the counters are updated atomically.
- **Java:** `ScheduledThreadPoolExecutor` (fixed pool of 4 threads) holding
  200,000 one-shot tasks in its `DelayQueue`; `ScheduledFuture.cancel(false)`
  retracts a task. Unlike the three event-loop entries there is no single
  loop thread: due callbacks execute concurrently on pool worker threads,
  so the counters are `AtomicLong`s and the drain is a `CountDownLatch`
  counted down once per timer (by its callback when fired, by the
  registering thread when the cancel succeeds).

## cp3: sync-arrow capture bug (documented compiler bug, verdict A)

A **sync** arrow callback captures the loop variable **by reference** in cp3
codegen: by the time a sync timer callback runs, the loop variable no longer
holds timer `n`, so the callback reads a dangling capture. **Async** arrow
callbacks capture by value and are exact. The cp3 entry therefore uses async
arrow callbacks (`setTimeout(async () => { ... }, delay)`) -- idiomatic for
timer callbacks. That is the only adaptation; the program structure is
otherwise the plain register-cancel-drain loop every other entry uses. No
other workaround (no per-iteration copies, no parameterised helper) is used,
so the row stays honest about the landed surface.

Reproduction evidence (temporary copy of the entry, deleted after probing;
only two changes from the shipped program: `async () =>` -> `() =>`, and
`N` 200,000 -> 2,000 to keep the probe cheap):

```
$ cp3c build src/index.cp3        # build succeeds
$ ./.cp3/out/index.exe            # expected at N=2000: fired=1333 sum=1332667
terminate called after throwing an instance of 'cp3::runtime::Thrown'   (stderr)
# stdout: (empty)
# exit code: -1073740791
```

So with sync arrows the program produces no output at all and aborts from an
uncaught runtime throw, instead of the exact result the async-arrow spelling
produces at the full 200,000 scale. (Other runs of this same defect have
manifested as silently wrong sums rather than a throw; either way the sync
spelling is unusable and the async spelling is exact.) This is a codegen
capture bug to fix in the compiler, not a benchmark workaround to grow.

## Why cpp/rust/goose sit this row out

- **cpp:** no timers or event loop in the C++ standard library; a file would
  hand-roll both. (Same omission as `async-fanout`.)
- **rust:** no timers or executor in Rust std; adding tokio/async-std
  compares dependencies. (Same omission as `async-fanout`.)
- **goose:** the vendored goose stdlib has only blocking `os.sleep_ms` -- no
  timer scheduler to register 200,000 timers with or to cancel them on. The
  only stdlib-shaped alternative, one thread per timer blocked in
  `os.sleep_ms`, would mean creating 200,000 OS threads for a row whose
  subject is scheduling overhead, so it is infeasible as well as
  off-subject.

The runner prints these reasons per row and still gates the remaining
languages.

## Standalone verification (single runs, this machine)

Each present entry was built and run once, standalone (not through the
suite). Wall times are single-run process wall times including interpreter /
runtime startup; they are evidence the row is correctly sized, not suite
medians.

| language | build | stdout | wall |
| --- | --- | --- | --- |
| cp3 | `cp3c build src/index.cp3` ok | `fired=133333 sum=13333266667` | 851 ms |
| js | `node main.mjs` | `fired=133333 sum=13333266667` | 1265 ms |
| java | `javac` ok | `fired=133333 sum=13333266667` | 1476 ms |
| go | `go build` ok | `fired=133333 sum=13333266667` | 3905 ms |
| python | `python main.py` | `fired=133333 sum=13333266667` | 4446 ms |

All five match the expected line exactly; `N = 200,000` needed no adjustment.

## Run one by hand

```bash
# go (from this case's go/ folder)
go build -o timer-density.exe main.go
./timer-density.exe

# js
node main.mjs

# python
python main.py

# java (from this case's java/ folder)
javac -d _classes Main.java
java -cp _classes Main

# cp3 (from this case's cp3/ folder; cp3c at the repo's windows-release build)
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

## Results

_Updated 2026-12-10T09:45:51 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * timer-density  expected = fired=133333 sum=13333266667 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  js          769.0    769.0   769.0    -  1.02x faster     99.2        -
  cp3         786.1    786.1   786.1    -      baseline     27.6      560
  go          887.9    887.9   887.9    -  1.13x slower     46.2     1770
  java        935.4    935.4   935.4    -  1.19x slower     93.6        3
  python     1780.9   1780.9  1780.9    -  2.27x slower     79.3        -
    +  output verified: 5/5 match oracle 'fired=133333 sum=13333266667'

gate: BIG WARN (fix this): timer-density: cp3 786 ms is 1.02x js (769 ms), tripwire 1.00x
```
