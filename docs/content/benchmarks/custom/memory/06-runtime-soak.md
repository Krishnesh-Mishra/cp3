---
title: "runtime-soak"
description: "A scaled-down soak (seconds, not 24 h), identical in all eight participating languages. SESSIONS = 2000, ROUNDS = 160, so each run performs 2000 160 = 320,000 sequential..."
---
A scaled-down soak (seconds, not 24 h), identical in all eight
participating languages. `SESSIONS = 2000`, `ROUNDS = 160`, so each run
performs `2000 * 160 = 320,000` sequential session steps.

Constants: `MOD = 1000003` (prime), `INIT0 = 13`, RSS limit
`512 MiB = 536870912` bytes.

## Workload (identical in every entry)

- State init (deterministic): `state[a] = (97*a + 13) % MOD` for
  `a = 0..1999`. Session 0's initial constant is therefore `13`.
- Each round `r = 0..159`, sessions run sequentially in order
  `a = 0..1999` (no concurrency anywhere):
  1. Receive the predecessor mailbox message. For `a > 0`,
     `pred = state[a-1]` — the predecessor's *current* state, i.e.
     already updated this round, since the loop is sequential. For
     `a = 0` there is no predecessor, so it reads its own initial
     constant: `pred = INIT0 = 13` (the same constant every round).
     Then `msg = (pred + r) % MOD`.
  2. Mock response: await the language's zero-delay sleep (see
     "Mock-response mechanisms" below), then hash:
     `h = (msg*31 + a + r) % MOD`.
  3. LCG state update: `state[a] = (state[a]*1103515245 + 12345 + h) % MOD`.
  4. Fold: `acc = (acc + h) % MOD` over all 320,000 ops.
- Persist cycles: after rounds 39, 79, 119 and 159 (i.e. every 40
  rounds, four cycles total), every entry serializes all session
  states to a temp file — one decimal integer per line, identical
  bytes in every language — drops the in-memory array, reloads it
  from the file, and unlinks/deletes the temp file before
  continuing. The cycle after round 159 also runs (write, drop,
  reload, unlink) even though no further rounds follow.
- RSS check: each entry reads its memory figure at start (before
  init) and at end (after the last persist cycle). Only the
  boolean `rss_growth_under_512MiB` (`end - start < 512 MiB`,
  printed as `1`/`0`) is folded; raw RSS is never printed or
  folded. The suite's own peak-RSS sampler in
  `benchmarks/runner/benchlib.py` (`run_measured`/`RssSampler`,
  kernel `PeakWorkingSetSize`) is the primary peak observation;
  the in-program figure here is a secondary self-check.

Mod-safe arithmetic: `state[a] < MOD`, so the LCG product
`state[a] * 1103515245` is at most ~1.1e15 — inside signed 64-bit
and inside JavaScript's safe-integer range (\< 2^53 ≈ 9.0e15) —
and `% MOD` is applied at every step in every language, so no
overflow divergence is possible between the i64, f64-backed and
bignum entries.

## Expected output

Two lines — the ops checksum, then the RSS-growth boolean:

```
417395
1
```

`417395` was derived mechanically by an independent Python
recomputation of the formula above (authoring check, run outside
the entries), and `1` was verified in every language standalone:
no entry's memory figure grew by anywhere near 512 MiB. The
expected string in `runner.py` is `'417395\n1'`.

## Mock-response mechanisms (stated, not hidden)

The one unavoidable per-language difference is the zero-delay
await in step 2. The loop is strictly sequential, so every
language can spell it with its standard library and no event
loop, executor, or thread-per-session fan-out is needed anywhere:

- **cp3**: `await sleep(0)` — cp3's real timer-backed sleep
  builtin, awaited at top level per session step. This is the
  runtime surface the row exists to soak.
- **python**: `await asyncio.sleep(0)` — a bare event-loop
  yield, not a kernel timer (the same asymmetry async-fanout
  documents). Plain lists, no classes are used for session state.
- **js**: `await sleep0()` where `sleep0()` returns
  `Promise.resolve()` — an await of an already-resolved value,
  the sequential spelling async-fanout phase 2 uses. A
  sequential `setTimeout(..., 0)` per step is not viable here:
  measured on this machine while authoring, 2,000 sequential
  `setTimeout(0)` awaits took 31 s (~15 ms each on Windows),
  extrapolating to over an hour at 320,000 steps. That measured
  infeasibility is the only reason JS does not use a timer.
- **go**: `time.Sleep(0)` (blocking zero-duration sleep).
- **java**: `Thread.sleep(0)` (blocking zero-duration sleep).
- **cpp**: `std::this_thread::sleep_for(std::chrono::milliseconds(0))`.
- **rust**: `std::thread::sleep(Duration::ZERO)`.
- **goose**: `sleep_ms(0)` from the vendored stdlib `os` module
  (blocking). Goose has no timer scheduler — that is why it sits
  out async-fanout/timer-density, whose subject is *concurrent*
  timers — but this row's subject is a *sequential* zero sleep,
  which `sleep_ms(0)` spells directly.

Contrast async-fanout: there, concurrent timers are the subject,
so cpp/rust (no stdlib timer/executor) and goose (no scheduler)
are genuine omissions. Here the await is sequential, so all
eight languages have a stdlib spelling and there are no
omissions (`omit` is empty in `runner.py`).

## RSS figures per language (fallbacks documented)

| language | figure read at start/end | notes |
| --- | --- | --- |
| cp3 | `process.memoryUsage().rss` (`std/process`) | real RSS bytes; heap fields are always 0 in cp3 |
| js | `process.memoryUsage().rss` | real RSS bytes |
| go | `runtime.MemStats.Sys` | total memory obtained from the OS |
| java | `Runtime.totalMemory() - freeMemory()` | heap-used **approximation**, not RSS — Java stdlib exposes no RSS figure |
| python | `resource.getrusage().ru_maxrss * 1024` where available | peak RSS in KiB on Linux; the stdlib `resource` module does not exist on Windows, hence a documented `0` fallback there |
| cpp | `0` fallback | real RSS needs a platform API (`GetProcessMemoryInfo`/psapi), not C++ stdlib; entry stays stdlib-only |
| rust | `0` fallback | std exposes no RSS on Windows (`GlobalMemoryStatus` is a platform binding; `/proc` is Linux-only) |
| goose | `0` guard | the vendored goose stdlib has no memory-usage surface |

For the paved-over entries the growth is `0 - 0`, so the boolean
is `1`; the benchlib sampler still reports the true peak per row.
Memory-API fallbacks are not omissions: every language runs the
full workload above.

## cp3 notes (exact)

- RSS comes from `std/process` `process.memoryUsage().rss`
  (real bytes), converted with `parseTo<i64>`.
- Native-mode ternary flags use typed `i64` constants
  (`ONE`/`ZERO`): a bare `? 1 : 0` into an `i64` is rejected with
  `CP3411: type mismatch: native mode has no implicit numeric
  conversion from 'number' to 'i64'` (reproduced while
  authoring).
- Reloading parses each generated line with
  `parseTo<i64>(raw)`. The build emits one warning, verbatim:

  ```
  src/index.cp3:62:1: warning: CP3521: parseTo with a non-literal string argument outside a try block can throw SyntaxError/RangeError at runtime
  ```

  Build exits 0 and the entry runs to the expected output; the
  parsed lines are program-generated integers, so the throw path
  is unreachable in this workload. Left natural.
- Goose spelling notes (exact): the vendored `os` module's
  functions are called unqualified after `import os;`
  (`write_file`, `read_file`, `delete_file`, `sleep_ms` — the
  state-hibernate-resume entry's spelling); assigning the
  reloaded growable array needs `copy(loaded)` (§4.1 copy
  semantics). Both reproduced as build errors while authoring
  and fixed as described.

## Standalone verification (authoring check)

One direct build + run per language (benchlib build commands,
single run, spawn-inclusive wall time on the authoring machine).
All eight printed exactly `417395\n1`, and no temp file remained
afterward (OS-temp file checked for the seven temp-dir entries,
the goose working-directory file for goose):

| language | wall time |
| --- | --- |
| js | 159 ms |
| java | 224 ms |
| rust | 1185 ms |
| goose | 1751 ms |
| python | 1816 ms |
| cpp | 2289 ms |
| cp3 | 2621 ms |
| go | 3451 ms |

Slowest is go at ~3.5 s — far under the ~20 s/run rescale
threshold, so `SESSIONS`/`ROUNDS` are unchanged. (js/java are
spawn-dominated at this scale; the natural Python/cp3 values
above show the row is not uniformly noise.)

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o runtime-soak.exe main.cpp
./runtime-soak.exe

# rust (benchlib picks the GNU target via rust_target_args() when
# link.exe is absent, as on the authoring machine)
rustc -C opt-level=3 --target x86_64-pc-windows-gnu -o runtime-soak.exe main.rs
./runtime-soak.exe

# go
go build -o runtime-soak.exe main.go
./runtime-soak.exe

# js
node main.mjs

# python
python main.py

# java
javac -d _classes Main.java
java -cp _classes Main

# cp3 (from this case's cp3/ folder; cp3c per repo convention,
# e.g. build/windows-release/bin/cp3c.exe in cp3/)
cp3c build src/index.cp3
./.cp3/out/index.exe

# goose (vendored binary lives in benchmarks/runner/goose/)
goose build -o runtime-soak.exe main.goose
./runtime-soak.exe
```

Rerun the row through the suite with
`python benchmarks/runner/run_benchmark.py --only runtime-soak`
and compare the `output` and `match` columns.

## Results

_Updated 2026-12-10T09:42:24 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * runtime-soak  expected = 417395
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         142.7    142.7   142.7    -  4.73x faster      5.2       30
  goose       190.0    190.0   190.0    -  3.55x faster      4.6       58
  js          291.0    291.0   291.0    -  2.32x faster     44.8        -
  rust        294.7    294.7   294.7    -  2.29x faster      4.9      846
  go          371.9    371.9   371.9    -  1.81x faster      7.1     1922
  java        535.1    535.1   535.1    -  1.26x faster     43.3        3
  cp3         674.5    674.5   674.5    -      baseline     10.9     1715
  python     1968.8   1968.8  1968.8    -  2.92x slower     23.6        -
    +  output verified: 8/8 match oracle '417395\n1'

gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 4.73x cpp (143 ms), tripwire 1.20x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 2.29x rust (295 ms), tripwire 1.20x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 1.81x go (372 ms), tripwire 1.00x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 2.32x js (291 ms), tripwire 1.00x
gate: BIG WARN (fix this): runtime-soak: cp3 674 ms is 1.26x java (535 ms), tripwire 1.00x
```
