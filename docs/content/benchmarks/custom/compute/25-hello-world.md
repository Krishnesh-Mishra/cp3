---
title: "hello-world"
description: "The smallest honest benchmark in the suite: start the process, write one line to standard output, exit. The output is identical everywhere:"
---
The smallest honest benchmark in the suite: start the process, write one line
to standard output, exit. The output is identical everywhere:

```
Hello, world!
```

What the suite measures is the whole spawn-to-exit wall time of the process,
including interpreter/runtime startup, compiled-binary load, and the exit
path. Because single runs of a task this small are dominated by noise (the
first run of a fresh binary can hit an antivirus scan on Windows), the suite
reports the best and the median over at least 15 runs instead of a single
number, and the raw run list is printed next to them.

This is the task where a fast compiler story shows up as "as fast as a native
binary": on the labeled run in `../results.md`, the cp3 binary's best spawn
time is within a few percent of the C++ and Rust binaries and clearly ahead of
Node and CPython startup.

## Language notes

- cpp / rust / go: compiled ahead of time; the measured process is the binary
  itself.
- cp3: `cp3c build` produces a native executable; the suite runs that binary,
  recompiling only when the entry changes.
- js: `node main.mjs`, so the number is Node startup plus the script.
- python: `python main.py`, so the number is CPython startup plus the script.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o hello-world.exe main.cpp
./hello-world.exe

# rust
rustc -O main.rs -o hello-world.exe
./hello-world.exe

# go
go build -o hello-world.exe main.go
./hello-world.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/hello-world/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/hello-world/cp3/src/index.cp3
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only hello-world`
(optionally `--hello-reps 30`) and read the `best_ms` and `median_ms` columns.

## Results

_Updated 2026-12-09T17:04:49 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * hello-world  expected = Hello, world! | spawn -> exit wall time; 2 runs | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  python      67.89    61.49   74.30   13.3  3.07x faster     11.0        -
  js          107.8    103.8   111.8    5.2  1.93x faster     35.2        -
  java        121.4    116.5   126.2    5.6  1.71x faster     39.0        0
  rust        145.6    14.69   276.6  127.2  1.43x faster      4.5      838
  cpp         157.6    108.2   207.0   44.3  1.32x faster      4.2       19
  cp3         208.1    105.2   311.0   69.9      baseline      5.5      508
  go          216.8    17.53   416.1  130.0  1.04x slower      5.9     1750
    +  output verified: 7/7 match oracle 'Hello, world!'

gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.32x cpp (158 ms), tripwire 1.20x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.43x rust (146 ms), tripwire 1.20x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.93x js (108 ms), tripwire 1.00x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 3.07x python (68 ms), tripwire 1.00x
gate: BIG WARN (fix this): hello-world: cp3 208 ms is 1.71x java (121 ms), tripwire 1.00x
```
