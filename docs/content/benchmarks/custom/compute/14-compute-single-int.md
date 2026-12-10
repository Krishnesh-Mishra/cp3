---
title: "compute-single-int"
description: "The same deterministic workload as ../compute-single/, but this tier is about integer representation: every entry does the whole Collatz count in its language's native..."
---
The same deterministic workload as `../compute-single/`, but this tier is about
integer representation: every entry does the whole Collatz count in its
language's native machine-integer type, never in a floating-point double.
Identical output in every language, one line, one integer:

```
131434424
```

## What each entry uses

| language | arithmetic type | notes |
| --- | --- | --- |
| cpp | `long long` | signed 64-bit, `-O2` |
| rust | `i64` | signed 64-bit, `rustc -O` |
| go | `int64` | `go build` defaults |
| js | `number` | the honest JS row: every intermediate stays below 2^53, so the double-based math is exact; no BigInt, because that would measure a different machine |
| python | `int` | exact arbitrary-precision integers, no wraparound |
| cp3 | `r_'i64'` | a real Rust `i64` in the native type system, not a double |

## Why a second Collatz task exists

`../compute-single/` lets cp3 run the loop with its `number` type, which is how
the beta-one compiler executes everything today. `compute-single-int` is the
tier that D65 (native type systems) unlocks: the cp3 entry is written to the
frozen spec with the inline raw type prefix `r_'i64'` and is deliberately not
runnable until that wave lands, so the row never pretends a double result is a
native-integer result. The five other languages run today.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o compute-single-int.exe main.cpp
./compute-single-int.exe

# rust
rustc -O main.rs -o compute-single-int.exe
./compute-single-int.exe

# go
go build -o compute-single-int.exe main.go
./compute-single-int.exe

# js
node main.mjs

# python
python main.py

# cp3 - expected to fail until the native type system wave lands
build/bin/cp3c.exe build benchmarks/cases/compute-single-int/cp3/src/index.cp3
```

The expected value is re-derived independently by `../../runner/oracle.py`
(`collatz_total`), which re-implements the workload in plain Python:

```bash
python benchmarks/runner/oracle.py
```

Rerun the whole tier with `python benchmarks/runner/run_benchmark.py --only
compute-single-int` and compare the `output` and `match` columns.

## Results

_Updated 2026-12-03T23:27:55 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ compute-single-int  expected = 131434424 (total Collatz steps for 1..1,000,000) | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        132.3    125.4   197.4  15.4   2.57x faster      4.6      839
  cpp         184.2    176.2   212.1   6.2   1.84x faster      4.2       22
  go          188.1    186.5   306.5  18.5   1.81x faster      5.7     1750
  java        255.5    250.6   287.9   4.5   1.33x faster     39.0        1
  cp3         339.7    321.7   404.6   7.0       baseline      6.0      512
  js         1061.0   1043.7  1140.6   3.5   3.12x slower     38.6        -
  python     6283.6   6242.5  6366.7   0.6  18.50x slower     11.0        -
    ✓  output verified: 7/7 match oracle '131434424'

gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.84x cpp (184 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 2.57x rust (132 ms), tripwire 1.20x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.81x go (188 ms), tripwire 1.00x
gate: BIG WARN (fix this): compute-single-int: cp3 340 ms is 1.33x java (256 ms), tripwire 1.00x
```
