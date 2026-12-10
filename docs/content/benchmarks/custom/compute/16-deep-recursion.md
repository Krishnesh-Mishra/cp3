---
title: "deep-recursion"
description: "Call-stack workload. Every language recurses to a fixed depth, returns the triangular sum, and folds that value into a checksum. The depth is deep enough to exercise stack..."
---
Call-stack workload. Every language recurses to a fixed depth, returns the
triangular sum, and folds that value into a checksum. The depth is deep enough
to exercise stack growth but shallow enough to fit a default native stack.

## Workload

Constants:

```text
DEPTH  = 5000
ROUNDS = 200
MOD    = 1000000007
```

The recursive function is:

```text
sumTo(0) = 0
sumTo(n) = n + sumTo(n - 1)    for n > 0
```

For each of `ROUNDS` rounds:

```text
checksum = (checksum * 31 + sumTo(DEPTH)) % MOD
```

`checksum` starts at `0`. `sumTo(5000)` is `12502500`.

One line, one integer: `292249866`.

## Why this task

It measures call overhead and stack growth at a depth that ordinary code
rarely reaches, without relying on tail-call optimization (the addition happens
after the recursive call, so no language may turn this into a loop). It
complements the flat compute loops and the allocation-heavy binary trees.

## Language notes

- cpp: plain recursive `long long sumTo(long long n)`.
- rust: plain recursive `fn sum_to(n: i64) -> i64`.
- go: plain recursive `func sumTo(n int64) int64`; Go grows goroutine stacks.
- js: plain recursive function; V8 handles 5,000 frames on the default stack.
- python: call `sys.setrecursionlimit(20000)` once at startup; the default
  1,000-frame limit is below the workload depth.
- java: plain recursive `static long sumTo(long n)`; the default stack handles
  5,000 frames.
- cp3: plain recursive `function sumTo(n: i64): i64`; the current compiler
  handles 5,000 frames (verified). Use `typeSystem: "rust"` in `package.json`.

Every round must start a fresh `sumTo(DEPTH)` call. No memoization, no
precomputed triangular number, and no manual loop replacing the recursion: the
recursive calls are the workload.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o deep-recursion.exe main.cpp
./deep-recursion.exe

# rust
rustc -C opt-level=3 -o deep-recursion.exe main.rs
./deep-recursion.exe

# go
go build -o deep-recursion.exe main.go
./deep-recursion.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java Main

# cp3
build/bin/cp3c.exe build benchmarks/cases/deep-recursion/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/deep-recursion/cp3/src/index.cp3
```

The value is re-derived independently by `../../runner/oracle.py`
(`deep_recursion_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the row with `python benchmarks/runner/run_benchmark.py --only deep-recursion`.

## Results

_Updated 2026-12-03T23:48:18 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ deep-recursion  expected = 292249866 | 5,000-deep recursion, 200 rounds | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  rust         8.88     8.19   182.6  201.5   1.69x faster      4.7      839
  go           9.86     9.39   359.7  241.4   1.52x faster      5.5     1750
  cpp         14.34    13.10   58.10   72.9   1.05x faster      2.3       22
  cp3         14.99    12.67   236.7  155.6       baseline      6.2      512
  js          64.65    60.04   91.36   14.5   4.31x slower     38.4        -
  java        65.26    63.10   115.4   22.6   4.35x slower     39.1        1
  python      156.6    145.3   178.3    8.0  10.45x slower     11.8        -
    ✓  output verified: 7/7 match oracle '292249866'

gate: note: deep-recursion: cp3 15.0 ms vs rust 8.9 ms is noise-scale, ratio not gated
gate: note: deep-recursion: cp3 15.0 ms vs go 9.9 ms is noise-scale, ratio not gated
```
