---
title: "word-frequency"
description: "Hash-map workload, identical in every language. A pinned integer LCG (state = (state 48271) % 2147483647, starting at state = 1) chooses, on each of 3,000,000 iterations, one..."
---
Hash-map workload, identical in every language. A pinned integer LCG
(`state = (state * 48271) % 2147483647`, starting at `state = 1`) chooses, on
each of 3,000,000 iterations, one of 64 words named `word00` ... `word63`; the
chosen word's count is incremented. Then the counts are folded into one
checksum by walking the vocabulary in fixed index order
(`checksum = (checksum * 31 + count) % 1000000007`). One line, one integer:

```
37425343
```

## Why the output is order-independent

The fold walks `word00, word01, ... word63` by name, not by whatever order the
language's hash map happens to iterate in, so map ordering can never change
the output. Every entry stores string keys in its idiomatic hash map: C++
`std::unordered_map<std::string, long long>`, Rust `HashMap`, Go `map`, JS
`Map`, Python `dict`, cp3 `Map` from `std/collections`.

The LCG is deliberately small enough to compute in 32-bit arithmetic but is
evaluated in 64-bit values everywhere; the multiplier, modulus and seed are
pinned in the source of every entry so no language can quietly disagree.

## Language notes

- JS uses a real `Map` (not a plain object) so the hash-map structure is being
  measured, not a shape transition on an object.
- Python uses `dict`, its native hash map.
- The cp3 entry uses the landed `std/collections` `Map` surface; it builds and
  prints the same folded checksum as the other entries.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o word-frequency.exe main.cpp
./word-frequency.exe

# rust
rustc -O main.rs -o word-frequency.exe
./word-frequency.exe

# go
go build -o word-frequency.exe main.go
./word-frequency.exe

# js
node main.mjs

# python
python main.py

# cp3 - expected to fail until the collections wave lands
build/bin/cp3c.exe build benchmarks/cases/word-frequency/cp3/src/index.cp3
```

The expected value is re-derived independently by `../../runner/oracle.py`
(`word_frequency_checksum`), which uses a plain Python dict and the same LCG:

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only word-frequency`
and compare the `output` and `match` columns.

## Results

_Updated 2026-12-03T23:40:29 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ word-frequency  expected = 37425343 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          52.57    45.69   390.6  125.6  1.95x faster      5.8     1762
  rust        68.24    63.83   265.3   70.4  1.50x faster      4.3      847
  cpp         70.41    64.15   165.4   37.8  1.46x faster      4.8       26
  cp3         102.5    99.20   345.0   67.6      baseline      6.5      824
  java        156.2    146.6   287.1   24.6  1.52x slower     70.9        1
  js          258.3    221.6   272.0    7.5  2.52x slower     39.2        -
  python      685.2    664.0   720.1    3.0  6.69x slower     11.1        -
    ✓  output verified: 7/7 match oracle '37425343'

gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.46x cpp (70 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.50x rust (68 ms), tripwire 1.20x
gate: BIG WARN (fix this): word-frequency: cp3 102 ms is 1.95x go (53 ms), tripwire 1.00x
```
