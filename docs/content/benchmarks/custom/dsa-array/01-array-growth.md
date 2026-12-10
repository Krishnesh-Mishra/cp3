---
title: "array-growth"
description: "Dynamic-array workload, identical in every language: start from an empty array, push 1..20,000,000 one value at a time while summing them as they are pushed, then pop the last..."
---
Dynamic-array workload, identical in every language: start from an empty
array, push `1..20,000,000` one value at a time while summing them as they are
pushed, then pop the last 10,000,000 entries back off. One line, one integer:

```
200000010000000
```

That number is the full sum `1 + 2 + ... + 20,000,000`; the pops happen after
it has been accumulated, so the value tests that every pushed element was the
right one, and the pop phase tests the array's shrink path (and keeps the
compiler from being able to skip the container entirely).

## What each entry intentionally does NOT do

No entry pre-reserves or pre-sizes the array. Doubling growth, element moves
during growth, and the final shrink are the workload. Go has no `pop()`;
reslicing (`values = values[:len(values)-1]`) is its idiomatic shrink and the
outcome is the same array state.

Sizes: 20,000,000 `i64`-sized elements is ~160 MB in the compiled entries and
in JS; the Python list holds 20M boxed integer objects and peaked around
830 MB in the labeled run. Peak RSS is reported per row in `../results.md`,
so the memory side of the story is visible next to the time.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o array-growth.exe main.cpp
./array-growth.exe

# rust
rustc -O main.rs -o array-growth.exe
./array-growth.exe

# go
go build -o array-growth.exe main.go
./array-growth.exe

# js
node main.mjs

# python
python main.py

# cp3 - expected to fail until the arrays wave lands
build/bin/cp3c.exe build benchmarks/cases/array-growth/cp3/src/index.cp3
```

The expected value is re-derived independently by `../../runner/oracle.py`
(`array_growth_sum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the whole tier with `python benchmarks/runner/run_benchmark.py --only
array-growth` and compare the `output` and `match` columns.

## Results

_Updated 2026-12-03T23:41:43 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ array-growth  expected = 200000010000000 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         80.95    77.34   314.4  75.0       baseline    158.7      513
  cpp         123.6    118.4   199.1  18.7   1.53x slower    261.3       23
  rust        143.0    137.2   351.0  40.4   1.77x slower    261.2      840
  go          216.9    197.2   626.4  49.7   2.68x slower    625.2     1750
  java        222.6    215.1   247.7   4.1   2.75x slower    554.8        1
  js          338.9    330.7   358.9   2.9   4.19x slower    363.4        -
  python     1735.5   1728.8  1829.0   1.7  21.44x slower    830.7        -
    ✓  output verified: 7/7 match oracle '200000010000000'
```
