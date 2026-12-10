---
title: "object-churn"
description: "Allocation-heavy workload, identical in every language: create a small mutable object per iteration for 5,000,000 iterations; each iteration's temporary is used once and dies..."
---
Allocation-heavy workload, identical in every language: create a small mutable
object per iteration for 5,000,000 iterations; each iteration's temporary is
used once and dies in scope, and every second one is also stored into a
growing array where it survives until the final fold. One line, one integer:

```
90641269
```

The exact workload, exactly as every entry implements it:

1. For `i in 0..5,000,000`: create `temp = Cell(i)`, then
   `acc = (acc + temp.value) % 1000000007`. The temporary is dead after use.
2. Every even `i` additionally creates `Cell(i)` and appends it to `kept`
   (2,500,000 survivors).
3. Fold: `checksum = acc`, then for every kept object in order,
   `checksum = (checksum * 31 + value) % 1000000007`, and print `checksum`.

## Why this shape

The task separates two allocation stories: the short-lived temporaries churn
the allocator (and each language's ability to scalarize what it can prove does
not escape), while the 2.5M survivors are real GC pressure and real memory.
The fold walks the survivors in creation order, so no language's iteration
order or object identity leaks into the output.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o object-churn.exe main.cpp
./object-churn.exe

# rust
rustc -O main.rs -o object-churn.exe
./object-churn.exe

# go
go build -o object-churn.exe main.go
./object-churn.exe

# js
node main.mjs

# python
python main.py

# cp3 - expected to fail until the classes wave lands
build/bin/cp3c.exe build benchmarks/cases/object-churn/cp3/src/index.cp3
```

The expected value is re-derived independently by `../../runner/oracle.py`
(`object_churn_checksum`) with no class instantiation at all, only the same
arithmetic, so a language entry can only match it by doing the same work:

```bash
python benchmarks/runner/oracle.py
```

Rerun the whole tier with `python benchmarks/runner/run_benchmark.py --only
object-churn` and compare the `output` and `match` columns.

## Results

_Updated 2026-12-03T23:41:08 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ object-churn  expected = 90641269 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%         vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         50.57    46.15   267.1  88.4       baseline     25.2      522
  go          94.02    63.42   464.8  97.9   1.86x slower     46.2     1751
  rust        149.8    144.5   377.9  41.8   2.96x slower     62.0      841
  java        205.9    167.4   261.5  15.2   4.07x slower    131.0        1
  cpp         351.3    346.3   415.1   5.7   6.95x slower     62.1       23
  js          428.7    392.2   606.4  13.8   8.48x slower    307.2        -
  python     1845.9   1762.8  1976.4   3.2  36.50x slower    234.3        -
    ✓  output verified: 7/7 match oracle '90641269'
```
