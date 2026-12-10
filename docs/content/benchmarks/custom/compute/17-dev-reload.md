---
title: "dev-reload"
description: "How fast is one edit -> rebuild -> rerun cycle in each language? The same one-line program as hello-world (console.log(\"Hello, world!\")); the runner flips the Hello/Hi string..."
---
How fast is one edit -> rebuild -> rerun cycle in each language? The same
one-line program as `hello-world` (`console.log("Hello, world!")`); the
runner flips the `Hello`/`Hi` string in a scratch copy of each source each
iteration, then re-measures the whole cycle (edit -> build -> run -> exit).
The committed sources are never modified and each language's build tool runs
exactly as it does in a normal dev session (`cp3 run`, a fresh incremental
`rustc`/`g++` build, `go run`, plain `node`/`python`/`javac`+`java`).

This task reports the median edit-to-output wall time per language — the
single number a developer feels when they save a change and re-run, and the
baseline the v0.2.5 fast-path work (`cp3 run`/`cp3 dev` per-module TUs +
incremental frontend + native hot patch) is measured against.

Per-language commands (identical one-line program everywhere):

| Language | Build + run |
| --- | --- |
| C++ | `g++ -std=c++20 -O3 -o <out> main.cpp` then run |
| Rust | `rustc -C opt-level=3 -o <out> main.rs` then run |
| Go | `y=go build && run` (go run semantics) |
| Java | `javac Main.java` then `java Main` |
| JavaScript | `node main.mjs` (no compile step) |
| Python | `python main.py` (no compile step) |
| cp3 | `cp3c run src/index.cp3` |

## 2026-11-13 baseline (cp3 0.2.4, before the v0.2.5 fast-run/dev work)

Measured with `python benchmarks/runner/run_benchmark.py --only dev-reload --cp3c build/windows-release/bin/cp3c.exe` (15 runs per language, alternating edit):

| Language | median ms | best ms |
| --- | --- | --- |
| python | 40.7 | 33.0 |
| js | 65.1 | 59.5 |
| java | 549.5 | 527.0 |
| rust | 714.7 | 611.5 |
| cpp | 728.3 | 704.2 |
| go | 1906.8 | 1750.0 |
| cp3 | 2751.8 | 2610.9 |

cp3 is ~4x slower than C++/Rust today (it recompiles the whole program per
change). This is the baseline the v0.2.5 per-module TU + incremental
frontend + native hot patch work is measured against.

## Results

_Updated 2026-12-09T17:06:13 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * dev-reload  expected = Hello, world! | one edit -> build -> rerun cycle; median/best/p95 across 2 alternating edits | media..
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      77.87    59.61   96.12  33.2  46.12x faster        -        -
  js          79.75    75.76   83.73   7.1  45.03x faster        -        -
  java        716.1    667.1   765.1   9.7   5.02x faster        -        -
  rust        965.0    734.1  1195.9  33.8   3.72x faster        -        -
  cpp        1288.0   1214.1  1361.9   8.1   2.79x faster        -        -
  go         2829.3   2191.0  3467.6  31.9   1.27x faster        -        -
  cp3        3591.2   2057.2  5125.2  60.4       baseline        -        -
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 2.79x cpp (1288 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 3.72x rust (965 ms), tripwire 1.20x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 1.27x go (2829 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 45.03x js (80 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 46.12x python (78 ms), tripwire 1.00x
gate: BIG WARN (fix this): dev-reload: cp3 3591 ms is 5.02x java (716 ms), tripwire 1.00x
```
