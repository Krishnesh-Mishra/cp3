---
title: "async-cancellation"
description: "Launch 50,000 asynchronous tasks that each wait a short delay, cancel every even-numbered task right after launch, and count how many tasks fired, how many were cancelled, and..."
---
Launch 50,000 asynchronous tasks that each wait a short delay, cancel every
even-numbered task right after launch, and count how many tasks fired, how
many were cancelled, and how many ran their cleanup (`finally`) path. The
row isolates per-task cancellation delivery plus guaranteed cleanup when
half of a large task fan-out is aborted mid-wait.

## Workload

Constants (identical in every entry):

```text
N               = 50000
BASE_DELAY_MS   = 500
delay_ms(n)     = BASE_DELAY_MS + (n % 20)      // 500..519 ms
```

Task structure (identical in every entry):

```text
run(n):
    try:
        wait delay_ms(n)          // cancellable wait; see mechanism notes
        fired_sum += n
    catch cancellation:
        cancelled += 1
    finally:
        finally_count += 1
```

Main body:

```text
launch run(0) .. run(49999)       // one task per n, all before any cancel
yield once                        // so every task has started its wait
cancel every even n               // n = 0, 2, 4, ... (25,000 cancels)
join all tasks
print fired_sum, cancelled, finally_count
```

## Expected stdout

Exactly 3 lines:

```text
fired_sum=625000000
cancelled=25000
finally=50000
```

Derivation: the cancelled evens never reach `fired_sum += n`, so `fired_sum`
is the sum of the odd indices `1 + 3 + ... + 49999`. There are 25,000 odd
indices and their sum is `25000^2 = 625000000`. Every even task is cancelled
while waiting (25,000), and every one of the 50,000 tasks runs its cleanup
counter on the way out, fired or cancelled.

## Why BASE_DELAY_MS is 500, not 80

The first cut of this row used a base delay of 80 ms (waits of 80-99 ms).
Standalone verification at 80 ms failed in Go: only 6,809 of the 25,000
evens were cancelled and `fired_sum` included evens whose timers fired
before the cancel loop reached them, because launching 50,000 goroutines
takes long enough that the earliest timers expire during launch. Per the
race this workload is prone to in slow-launch languages, the common base
delay was raised 80 -> 500 ms in **all** entries (waits of 500-519 ms),
keeping the structure identical; the Go entry additionally uses a start
gate (below) so launch stagger cannot re-enter the cancel window.

## Per-language mechanisms

Native cancellation per ecosystem standard library only; no third-party
packages anywhere. The constants, generation, task structure and output
lines are identical in every entry; the cancellation primitive is the
language's own, and the unavoidable differences are:

- **go**: one goroutine per task, each selecting between `time.After(delay)`
  and its own `context.WithCancel` context; the main goroutine calls every
  even task's `CancelFunc`, and a `sync.WaitGroup` joins. Cleanup is a
  `defer` (registered before the `WaitGroup.Done` defer, so it runs first).
  *Gate:* the goroutines park on a start channel that main closes after
  the launch loop, then yields once (`runtime.Gosched`) and cancels. This
  is the async-fanout Java start-gate pattern; without it, goroutine launch
  stagger (50,000 goroutines plus timers) lets early timers fire before
  the cancel loop on a busy machine. The cancellation itself is plain
  context cancellation.
- **js**: one `AbortController` per task. The task races its
  `setTimeout` sleep against a promise that rejects on the signal's
  `"abort"` event (`Promise.race`); aborting an even index rejects its
  wait, the `catch` counts the cancellation, and `finally` always counts
  the cleanup. Invoking an async function runs it synchronously to its
  first await, so every timer is registered during launch, and the abort
  loop is synchronous JavaScript, so no timer can fire before its abort
  lands.
- **python**: one `asyncio.Task` per task (`asyncio.create_task`). The
  task awaits `asyncio.sleep(delay)`; the main coroutine yields once with
  `asyncio.sleep(0)` so every task has run to its sleep, then calls
  `task.cancel()` on every even task. Cancellation raises
  `CancelledError` at the sleep point; the task counts it, re-raises (so
  the task still ends cancelled), and `finally` counts the cleanup.
  `asyncio.gather(..., return_exceptions=True)` joins all 50,000.
- **java**: one virtual thread per task (`Thread.ofVirtual()`), parked in
  `Thread.sleep(delay)`. A start-gate `CountDownLatch` (the async-fanout
  Java pattern) holds every task until all 50,000 exist, the main thread
  yields once (`Thread.yield()`), then `Thread.interrupt()`s every even
  task; the interrupted sleep throws `InterruptedException`, counted as
  the cancellation, and `finally` counts the cleanup. *Mechanism
  difference, stated not hidden:* Java has no abort signal wired into a
  timer, so interrupt is the cancellation primitive; the gate keeps
  virtual-thread launch stagger out of the cancel window the same way the
  Go entry's gate does. Counters are `AtomicLong` because the virtual
  threads run concurrently.
- **cp3**: attempted, fails to build. See the bug report below. The entry
  is written as the natural mirror of the JS entry - `new
  AbortController()`, pass `controller.signal` to each task, race the
  pending `sleep` against the abort signal, `abort()` the evens, clean up
  in `finally` - with no cooperative precomputed-cancel-mask fallback
  (that would change the semantics: the mask would decide the outcome
  instead of testing whether cancellation can be delivered to a pending
  wait). There is deliberately **no cp3 omit** in `runner.py`: like other
  cp3-failing rows, the entry is attempted and the compiler's diagnostic
  is reported by the suite instead of a timing.

## Why cpp / rust / goose sit this row out

Recorded in `runner.py`'s `omit` dict, following the async-fanout and
timer-density precedents:

- **cpp**: `no timers or event loop in the C++ standard library; a file
  would hand-roll both`. `std::stop_token`/`std::jthread` cancellation
  needs either one OS thread per sleeping task (50,000 threads is
  infeasible) or a hand-written thread pool/scheduler, which would
  measure the hand-written scheduler rather than a stdlib async surface.
- **rust**: `no timers or executor in Rust std; adding tokio/async-std
  compares dependencies`. Same shape as C++: stdlib-only Rust would have
  to hand-roll a thread pool with stop checks (and tokio is out under the
  stdlib-only rule), measuring the hand-roll, not Rust.
- **goose**: `vendored stdlib has only blocking os.sleep_ms, no timer
  scheduler or task/thread surface; 50,000 concurrent cancellable waits
  are infeasible on a single blocking thread`. The vendored Goose stdlib
  (`benchmarks/runner/goose/stdlib/os.goose`) exposes `sleep_ms` as a
  blocking call and has no threads, channels or async tasks; existing
  Goose entries are all single-threaded. A cooperative sequential loop
  would sleep 25,000 times in series (over 12,000 s at the final
  constants) and would not be 50,000 concurrent tasks at all.

## cp3 bug report

Building the cp3 entry with the canonical compiler
(`build/windows-release/bin/cp3c.exe`, invoked as `cp3c build
src/index.cp3` inside `cp3/`) fails during name resolution because cp3
has no `AbortController` in scope (there is also no `Promise.cancel` to
cancel a pending wait with, and no abort signal wired into `sleep`):

```text
src/index.cp3:55:1: error: CP3301: cannot find name 'AbortController'; did you mean 'controller'?
```

Exact reproduction, from the repo root on Windows:

```powershell
cd benchmarks/custom/compute/async-cancellation/cp3
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
```

The build exits non-zero and prints the CP3301 line above (followed by a
downstream cascade, `CP3414: property 'abort' does not exist on type
'unknown'` at the `controllers[m].abort()` call, because the unresolved
`new AbortController()` leaves the controller type `unknown`; the suite's
`first_diagnostic` surfaces the CP3301 line). Line 55 is the natural
spelling `const controller = new AbortController();` in the launch loop.
What is missing is an `AbortController`/`AbortSignal` surface whose abort
can cancel a pending `sleep`/`Promise` wait (the async-fanout row shows
`sleep` timers and `Promise.race`/`Promise.all` exist; cancellation of a
pending wait does not). When that surface lands, this entry participates
automatically - it needs no editing.

## Run one by hand

From each language's folder:

```bash
# go
go build -o async-cancellation.exe main.go
./async-cancellation.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java Main

# cp3 (fails to build today; see the bug report above)
# in the cp3 folder:
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
```

Rerun the row through the suite and compare the `output` and `match`
columns; the expected value in `runner.py` is the 3-line output above.

## Results

_Updated 2026-12-10T09:45:31 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * async-cancellation  expected = fired_sum=625000000
cancelled=25000
finally=50000 | cross-language checksum | median/best/p9..
  lang    median ms  best ms  p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------
  js         1157.4   1157.4  1157.4    -       -    288.7        -
  go         1222.8   1222.8  1222.8    -       -    464.8     1900
  python     1298.0   1298.0  1298.0    -       -    112.5        -
  java       1450.3   1450.3  1450.3    -       -    137.2        3
  cp3             -        -       -    -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:55:1: error: CP3301: cannot find name 'AbortController'; did you mean 'controller'?
    +  output verified: 4/4 match oracle 'fired_sum=625000000\ncancelled=25000\nfinally=50000'
```
