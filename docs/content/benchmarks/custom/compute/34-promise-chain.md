---
title: "promise-chain"
description: "Build one long promise chain and await its tail:"
---
Build one long promise chain and await its tail:

- Start from a resolved `0`.
- Call `.then()` `CHAIN = 2,000,000` times in one synchronous loop. Link
  `i`'s continuation takes the previous value `v`, counts one side-effect
  increment, and returns `v + 1`.
- Await the final promise and print the final value and the side count.

This is `.then()` *chaining*, not a sequential-await loop: all 2,000,000
links are created (as pending continuations) before any of them runs, and
the value then flows through the built chain. That is a different workload
from async-fanout phase 2, which awaits an already-resolved value 10,000
times in a row and never builds a continuation chain.

## Expected stdout

Exactly 2 lines:

```text
final=2000000
side=2000000
```

Derivation: the start value is 0 and every one of the 2,000,000
continuations adds 1, so the final value is `CHAIN`; every continuation
also increments the side counter exactly once, so the side count is
`CHAIN` too. The two numbers agreeing is the cross-check that every link
ran exactly once, in order.

## Final CHAIN = 2,000,000 (not reduced)

The original constant was kept. Feasibility was checked standalone, once
per present language, at the full 2,000,000 (wall and peak RSS below are
from that single verification run, sampled with the runner's
`run_measured` peak-working-set sampler; they are not suite medians):

| language | wall | peak RSS | exact stdout match |
| --- | --- | --- | --- |
| java | 0.51 s | 101 MB | yes |
| go | 0.76 s | 192 MB | yes |
| rust | 0.81 s | 372 MB | yes |
| js | 0.92 s | 433 MB | yes |
| cpp | 1.05 s | 254 MB | yes |
| python | 8.35 s | 502 MB | yes |

No language overflowed, OOMed, or exceeded 20 s, so no common-scale
reduction was needed: the same `CHAIN = 2000000` is in every entry. The
predicted risks did materialise as *memory*, not failure: the hand-rolled
Python chain retaining every link peaks at about 502 MB, and JS retaining
2,000,000 pending promises peaks at about 433 MB. The fastest language
(Java, ~0.2-0.5 s across the verification runs; JS at ~0.9 s) stays well
above the 100 ms noise floor.

## Per-language mechanisms

Native promise/future chaining where the standard library has it (JS,
Java); elsewhere a minimal hand-rolled future with one shared shape, so
the hand-rolled entries are comparable with each other:

- **Shared hand-rolled shape (cpp, rust, go, python):** a `Future` holds a
  value, a done flag, and a list of queued continuations
  `(fn, next future)`. `then(fn)` creates the next future, queues
  `(fn, next)` on this one, and returns the next *without running
  anything*. The build loop therefore retains the whole chain of pending
  futures. Resolving the head with `0` drives every queued continuation
  iteratively through an explicit worklist: pop a future, run each queued
  continuation on its value, resolve its next future with the result, and
  append that next future to the worklist. No step recurses into the next
  link, so chain depth never consumes call stack. Each future's
  continuation list is taken/cleared as the drive passes it, which severs
  the retained chain link by link (in C++ and Rust this also avoids a
  recursive 2,000,000-deep destructor/drop of the link chain). Awaiting
  the tail is reading its value after the drive. The continuation body is
  identical everywhere: count one side increment, return `v + 1`.
- **js:** native promises. `Promise.resolve(0)`, then `p.then(...)` called
  2,000,000 times in one synchronous loop, so all links are pending
  promises before the microtask queue drains them; `await p` yields the
  final value. This is the reference shape the other entries mirror.
- **java:** native `CompletableFuture`. `completedFuture(0L)`, then
  `thenApply` called 2,000,000 times; `join()` awaits the tail. Mechanism
  difference, observed and stated: `thenApply` on an already-completed
  stage runs its function in the calling thread, and every source stage
  here is already complete as the loop builds, so links complete as they
  are built instead of accumulating 2,000,000 pending stages (peak
  ~101 MB against JS's ~433 MB). The stage count, continuation body and
  output are unchanged.
- **cpp:** hand-rolled future (shared shape above; `std::shared_ptr`
  links, `std::function` continuations). There is no stdlib promise
  continuation to use: `std::packaged_task`/`std::future` gained `.then`
  only with C++26 `std::promise` continuations, which this toolchain's
  `-std=c++20` does not provide, so the minimal future is hand-rolled and
  documented as such rather than importing a library.
- **rust:** hand-rolled future (shared shape above; `Rc<RefCell<Future>>`
  links, `Rc<dyn Fn>` continuations, side counter in an `Rc<Cell<i64>>`),
  std-only, no tokio. The drive is the explicit worklist in `resolve()`
  *instead of* nested `poll()` calls: a `Box<dyn Future>` chain polled
  from the tail recurses one poll frame per link and would overflow the
  stack long before 2,000,000 links, which is exactly the failure this
  shape avoids. Included (not omitted) because the iterative worklist
  form is feasible at the common CHAIN; see the entry header.
- **go:** hand-rolled future (shared shape above). Go's standard library
  has no promise/`then` surface (channels and goroutines are a different
  primitive), so the queueing future is written out in the entry.
- **python:** hand-rolled future (shared shape above), plain objects (no
  `__slots__`), stdlib `collections.deque` as the drive worklist (popped
  futures are released as the drive advances; the peak is the retained
  build phase, ~502 MB measured). The continuation is one named function
  passed to every `then()`; `nonlocal side` performs the increment.
- **cp3:** attempted, fails to build. See the bug report below. The entry
  is written as the natural mirror of the JS entry - `Promise.resolve(0)`,
  a loop of `p = p.then(v => ...)` reassignments, `await p` - with no
  sequential-await substitution (that would be async-fanout phase 2, a
  different workload). There is deliberately **no cp3 omit** in
  `runner.py`: like other cp3-failing rows, the entry is attempted and
  the compiler's diagnostic is reported by the suite instead of a timing.

## Why goose sits this row out

Recorded in `runner.py`'s `omit` dict: the vendored Goose has no
closures/function values to store as a continuation and no heap
references for a self-referential future (callback-emitter documents
"Goose has no closures" and stores captured state in structs instead;
binary-search-heap likewise pools nodes in arrays because there are no
references). A minimal `then(fn)` future - a callback value plus a
next-future link - therefore cannot be expressed: an array-of-indices
simulation would have to hardcode the one continuation body
(`v + 1`, side increment) in the drive loop and would measure array
appends, not promise chaining. The row omits goose rather than publishing
that different workload under this name.

## cp3 bug report

Building the cp3 entry with the canonical compiler
(`build/windows-release/bin/cp3c.exe`, invoked as `cp3c build
src/index.cp3` inside `cp3/`) fails in semantic analysis. Exact output
(exit code 1; each error line is followed by a `help:` line pointing at a
per-run temporary HTML diagnostic file, whose path varies per run):

```text
src/index.cp3:27:1: error: CP3401: type mismatch: cannot assign 'Promise<number>' to 'Promise<i64>'
src/index.cp3:29:1: error: CP3401: type mismatch: cannot assign 'Promise<unknown>' to 'Promise<i64>'
src/index.cp3:35:1: error: CP3414: value of type 'unknown' is not assignable to 'i64' without a type check
```

Exact reproduction, from the repo root on Windows:

```powershell
cd benchmarks/custom/compute/promise-chain/cp3
..\..\..\..\..\build\windows-release\bin\cp3c.exe build src/index.cp3
```

The chain-blocking diagnostic is the line-29 CP3401: the natural
spelling `p = p.then(v => ...)` reassigns `p`, but sema gives the
`.then()` result the type `Promise<unknown>`, which cannot be assigned
back to `Promise<i64>`. Two neighbouring diagnostics bracket it: line 27
(`let p: Promise<i64> = Promise.resolve(0);`) first fails because
`Promise.resolve(0)` infers `Promise<number>`, and line 35
(`const result: i64 = await p;`) fails with CP3414 because the awaited
value stays `unknown`. The suite's `first_diagnostic` surfaces the first
line (the line-27 CP3401); all three are quoted above. What is missing
is a typed `.then()` whose result is `Promise<T>` for a continuation
returning `T`, so the JS-mirroring chain spelling type-checks. When that
lands, this entry participates automatically - it needs no editing.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o promise-chain.exe main.cpp
./promise-chain.exe

# rust (the suite selects the x86_64-pc-windows-gnu target when no MSVC
# linker is present; plain rustc -O on a host with link.exe is equivalent)
rustc -C opt-level=3 -o promise-chain.exe main.rs
./promise-chain.exe

# go
go build -o promise-chain.exe main.go
./promise-chain.exe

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
columns; the expected value in `runner.py` is the 2-line output above.

## Results

_Updated 2026-12-10T09:42:44 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * promise-chain  expected = final=2000000
side=2000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%  vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------
  java        363.7    363.7   363.7    -       -    102.2        2
  js          848.5    848.5   848.5    -       -    432.7        -
  rust        862.9    862.9   862.9    -       -    372.3      844
  go          993.2    993.2   993.2    -       -    221.1     1762
  cpp        1027.3   1027.3  1027.3    -       -    254.4       47
  python     2858.6   2858.6  2858.6    -       -    501.7        -
  cp3             -        -       -    -       -        -        -
    ! cp3  not runnable yet: src/index.cp3:27:1: error: CP3401: type mismatch: cannot assign 'Promise<number>' to 'Promise<i64>'
    +  output verified: 6/6 match oracle 'final=2000000\nside=2000000'
```
