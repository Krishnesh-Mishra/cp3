---
title: "typed-array-sum"
description: "Numeric-memory workload, identical in every language. Allocate two fixed-size typed arrays with SIZE = 1,000,000 elements:"
---
Numeric-memory workload, identical in every language. Allocate two fixed-size
typed arrays with `SIZE = 1,000,000` elements:

1. a `Float64Array` / `double[]` / `Vec<f64>` / `[]float64` / `array('d')`
2. a `Uint8Array` / `byte[]` / `Vec<u8>` / `[]byte` / `bytearray`

Fill them with a deterministic pattern (no random source):

```text
values[i] = (i % 97) * 0.5 + (i % 13) * 0.25
bytes[i]  = (i * 31 + 7) % 256
```

The float pattern is a multiple of 0.25 and every partial sum stays far below
2^53, so the addition is exact in IEEE-754 doubles regardless of order. Sum
the float array `ROUNDS = 32` times, add the rounds together, then read the
byte array once and fold everything into one integer:

```text
scaled    = trunc(total * 4)
checksum  = (scaled + byte_total) % 1000000007
checksum  = (checksum * 31 + SIZE + ROUNDS) % 1000000007
```

One line, one integer: `135618465`.

## Why this task

It measures the typed-array allocation, fill, element read and reduction path,
not allocation growth: both arrays are fixed-size from the first statement.
The float sum is the hot loop; the byte pass keeps a second element width in
the workload.

## Language notes

- cpp: `std::vector<double>` / `std::vector<std::uint8_t>`.
- rust: `Vec<f64>` / `Vec<u8>`.
- go: `[]float64` / `[]byte`.
- js: `Float64Array` / `Uint8Array`.
- python: `array('d')` / `bytearray` (the stdlib typed-array shapes).
- cp3: built-in `Float64Array` / `Uint8Array` and their `ArrayBuffer`
  backreferences. cp3's typed-array element read with a runtime index is typed
  `number | null | undefined`, and arithmetic on that union does not codegen
  yet, so the cp3 entry reads the same buffers through `DataView` views
  (`getFloat64(..., true)` and `getUint8`). The storage, fill and indexing
  writes are the typed arrays themselves; only the scalar read path goes
  through the landed `DataView` surface.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o typed-array-sum.exe main.cpp
./typed-array-sum.exe

# rust
rustc -O main.rs -o typed-array-sum.exe
./typed-array-sum.exe

# go
go build -o typed-array-sum.exe main.go
./typed-array-sum.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/typed-array-sum/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/typed-array-sum/cp3/src/index.cp3
```

The value is re-derived independently by `../../runner/oracle.py`
(`typed_array_sum_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the row with `python benchmarks/runner/run_benchmark.py --only typed-array-sum`.

## Results

_Updated 2026-12-03T23:39:20 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ typed-array-sum  expected = 135618465 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  cpp         28.94    27.43   97.58   59.8   1.43x faster     12.9       24
  rust        37.63    32.89   292.0  126.5   1.10x faster     12.9      843
  cp3         41.41    39.41   247.0   97.2       baseline     14.8      562
  go          57.73    37.72   484.5  123.2   1.39x slower     15.6     1750
  js          101.6    94.31   125.2    9.1   2.45x slower     49.0        -
  java        163.1    106.6   199.7   24.5   3.94x slower     48.5        1
  python     1492.0   1446.6  1698.3    5.9  36.03x slower     20.2        -
    ✓  output verified: 7/7 match oracle '135618465'

gate: BIG WARN (fix this): typed-array-sum: cp3 41 ms is 1.43x cpp (29 ms), tripwire 1.20x
gate: WARN typed-array-sum: cp3 41 ms is 1.10x rust (38 ms), watch 1.05x
```
