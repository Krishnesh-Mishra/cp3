---
title: "env-injection"
description: "Environment-lookup workload, identical in all six languages. The suite runner injects one fixed variable into every child process for this task only:"
---
Environment-lookup workload, identical in all six languages. The suite runner
injects one fixed variable into every child process for this task only:

```text
CP3_BENCH_ENV=cp3-benchmark-value
```

Each iteration performs a fresh environment read and folds the value's length,
byte sum, first byte and last byte into the running checksum:

```text
checksum = (checksum * 31 + value.length) % 1000003
checksum = (checksum * 31 + byte_sum)     % 1000003
checksum = (checksum * 31 + value[0])     % 1000003
checksum = (checksum * 31 + value[-1])    % 1000003
```

One line, one integer: `133644`.

A missing variable is an error in every entry, so a run without the injection
fails instead of silently measuring an empty string. The runner merges the
variable over the inherited environment only for this task; other tasks see
the normal environment.

## Language notes

- cpp: `std::getenv` on every iteration.
- rust: `std::env::var` on every iteration.
- go: `os.Getenv` on every iteration.
- js: `process.env.CP3_BENCH_ENV` on every iteration.
- python: `os.environ["CP3_BENCH_ENV"]` on every iteration.
- cp3: `env.get<string>("CP3_BENCH_ENV")` from `std/env` on every iteration.

## Run one by hand

From each language's folder, set the variable first:

```bash
# cpp
g++ -std=c++20 -O3 -o env-injection.exe main.cpp
CP3_BENCH_ENV=cp3-benchmark-value ./env-injection.exe

# rust
rustc -O main.rs -o env-injection.exe
CP3_BENCH_ENV=cp3-benchmark-value ./env-injection.exe

# go
go build -o env-injection.exe main.go
CP3_BENCH_ENV=cp3-benchmark-value ./env-injection.exe

# js
CP3_BENCH_ENV=cp3-benchmark-value node main.mjs

# python
CP3_BENCH_ENV=cp3-benchmark-value python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/env-injection/cp3/src/index.cp3
CP3_BENCH_ENV=cp3-benchmark-value build/bin/cp3c.exe run benchmarks/cases/env-injection/cp3/src/index.cp3
```

On PowerShell, use `$env:CP3_BENCH_ENV = "cp3-benchmark-value"` before the
command. The oracle value is re-derived by `../../runner/oracle.py`
(`env_injection_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only env-injection`.

## Results

_Updated 2026-12-03T23:44:37 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ env-injection  expected = 133644 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  cp3         56.44    51.98   285.1  88.8      baseline      6.5      842
  java        124.0    112.1   161.7  11.8  2.20x slower     60.8        1
  rust        132.3    127.6   345.5  42.7  2.34x slower      4.8      840
  go          160.8    156.7   531.3  58.1  2.85x slower     12.6     1755
  cpp         185.3    177.6   262.1  14.5  3.28x slower      4.2       23
  js          346.0    330.8   403.7   7.2  6.13x slower     40.7        -
  python      388.3    383.4   424.3   4.2  6.88x slower     11.1        -
    ✓  output verified: 7/7 match oracle '133644'
```
