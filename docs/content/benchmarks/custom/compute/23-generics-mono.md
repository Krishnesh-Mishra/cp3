---
title: "generics-mono"
description: "The same 2,000,000-iteration sum is run twice in the same program: once through a generic wrapper type plus a generic function, once through a hand-written concrete type. One..."
---
The same 2,000,000-iteration sum is run twice in the same program: once
through a generic wrapper type plus a generic function, once through a
hand-written concrete type. One line of output, two integers:

```
998986007 998986007
```

Both totals are `sum(0..2,000,000) % 1000000007`, computed by two code paths
that must agree; the interesting reading is the intra-language ratio between
the two timings, not the absolute time.

## The exact shape

- Generic path: create `Box(i)` (a generic wrapper holding a value), call a
  generic `sumBox(...)` on it, fold the returned value into an accumulator
  with `% 1000000007`.
- Concrete path: create `NumberBox(i)` (a normal hand-written class/struct
  holding the same integer) and fold `box.get()` in the same way.

Every language runs both loops in one process, so allocator state, GC warmth
and CPU frequency are shared between the two halves and the comparison is as
fair as a single process can make it.

## Language notes

- C++: `template <typename T> struct Box` plus `template <typename T> T
  sumBox(...)`; the concrete struct is a separate hand-written type.
- Rust: `Boxed<T>` generic struct and a generic `sum_box<T>` function; the
  concrete struct is separate; the name `Boxed` avoids colliding with `std::Box`.
- Go: `Box[T any]` and `sumBox[T any]`; Go instantiates generics per type at
  compile time, so the two loops compile to comparable direct code.
- JS and Python have no type parameters at all. Both loops are plain classes
  and functions in those entries and the ratio is expected to hover at 1.0;
  that is the honest reading for languages where monomorphization does not
  exist, and the row is kept so the table does not silently skip them.
- cp3: the generic class and generic function use the landed generics
  surface; the entry builds and prints the same two checksums as the others.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o generics-mono.exe main.cpp
./generics-mono.exe

# rust
rustc -O main.rs -o generics-mono.exe
./generics-mono.exe

# go
go build -o generics-mono.exe main.go
./generics-mono.exe

# js
node main.mjs

# python
python main.py

# cp3 - expected to fail until the generics wave lands
build/bin/cp3c.exe build benchmarks/cases/generics-mono/cp3/src/index.cp3
```

Both expected values are re-derived independently by `../../runner/oracle.py`
(`generics_mono_totals`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the whole tier with `python benchmarks/runner/run_benchmark.py --only
generics-mono` and compare the `output` and `match` columns.

## Results

_Updated 2026-12-03T23:43:24 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ generics-mono  expected = 998986007 998986007 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%         vs cp3  RSS MiB  bin KiB
  ──────────────────────────────────────────────────────────────────────────
  go          24.45    23.94   262.6  156.3   1.25x faster      5.8     1750
  rust        26.57    26.10   249.6  143.2   1.15x faster      4.2      839
  cpp         26.74    24.93   98.85   63.6   1.14x faster      4.6       22
  cp3         30.49    27.35   212.0  113.2       baseline      6.3      512
  js          84.91    81.54   88.75    3.0   2.78x slower     40.6        -
  java        113.1    101.0   128.2    8.1   3.71x slower     52.1        2
  python      624.5    618.4   669.1    3.0  20.48x slower     11.2        -
    ✓  output verified: 7/7 match oracle '998986007 998986007'

gate: WARN generics-mono: cp3 30 ms is 1.14x cpp (27 ms), watch 1.05x
gate: WARN generics-mono: cp3 30 ms is 1.15x rust (27 ms), watch 1.05x
gate: BIG WARN (fix this): generics-mono: cp3 30 ms is 1.25x go (24 ms), tripwire 1.00x
```
