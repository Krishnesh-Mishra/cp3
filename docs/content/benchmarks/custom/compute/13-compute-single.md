---
title: "compute-single"
description: "The Collatz sequence uses binary64 arithmetic. Step counts remain integers. The paired compute-single-int case measures the same sequence with integer arithmetic."
---
The Collatz sequence uses binary64 arithmetic. Step counts remain integers. The paired `compute-single-int` case measures the same sequence with integer arithmetic.

One deterministic integer workload, identical in all six languages: for every
start value in `1..1,000,000`, count the steps the Collatz sequence
(`n -> n/2` when even, `n -> 3n+1` when odd) takes to reach `1`, and print the
sum. One line of output, one integer:

```
131434424
```

Integers only - no floating-point formatting anywhere - so the outputs must
be byte-identical, and they are. Every intermediate value stays below 2^53,
so even the double-based JS and cp3 entries represent it exactly.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o compute-single.exe main.cpp
./compute-single.exe

# rust
rustc -O main.rs -o compute-single.exe
./compute-single.exe

# go
go build -o compute-single.exe main.go
./compute-single.exe

# js
node main.mjs

# python
python main.py

# cp3 - from the repo root; this one runs today
build/bin/cp3c.exe run benchmarks/cases/compute-single/cp3/src/index.cp3
```

## Verification record (2026-10-18, post-P1, cp3c 0.1.0-beta.1)

All six entries were built and run, and all six printed `131434424`. That
includes the cp3 entry, which deliberately sticks to the subset the current
compiler implements (functions, `while`, `if`/`else`, `%`, arithmetic) and is
exactly what the suite's cross-check column compares (`match: ref/ok`).

Wall-clock timings from the labeled run in `../results.md`
(`runner/results/2026-10-18T0803-local/`, best of 2 runs each, process startup
included):

| language | best wall time |
| --- | --- |
| rust | 130 ms |
| cpp | 151 ms |
| go | 193 ms |
| js (node) | 1081 ms |
| cp3 | 162 ms |
| python | 9622 ms |

The cp3 row: close behind the native pack after the P1 wave (1.08x C++ and
1.25x Rust), 6.7x faster than V8 and ≈59x faster than CPython. The remaining
native ratio is what the performance gate flags as `BIG WARN (fix this)`
(D67 tiering); closing it is the performance wave's checklist - this table is
the honest state of the beta-one codegen for number-heavy loops, not an
implementation trick. Pure CPython bytecode being ~64x behind C++ here is
also the result, not a flaw in the entry. Rerun it on your machine - `python
../run_benchmark.py --only compute-single` - before quoting any of it.

## Results

_Updated 2026-12-09T17:03:32 by `python benchmarks/runner/run_benchmark.py --only compute-single,hello-world,string-churn,dev-reload,array-parallel-sort,health-server,json-post-route --reps 1 --hello-reps 2 --seconds 2 --latency 20 --warmup 10`._

```text
  * compute-single  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms   p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  cp3        1577.5   1577.5   1577.5    -       baseline      6.9      520
  js         1914.9   1914.9   1914.9    -   1.21x slower     37.1        -
  cpp        2130.7   2130.7   2130.7    -   1.35x slower      4.7       19
  java       2233.8   2233.8   2233.8    -   1.42x slower     38.7        1
  rust       2674.1   2674.1   2674.1    -   1.70x slower      6.4      838
  go        15109.9  15109.9  15109.9    -   9.58x slower      8.0     1754
  python    28098.4  28098.4  28098.4    -  17.81x slower     10.9        -
    +  output verified: 7/7 match oracle '131434424'
```
