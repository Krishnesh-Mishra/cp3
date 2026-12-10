---
title: "path-join"
description: "Path-manipulation workload, identical in all six languages. Repeat 170,000 times over one fixed segment list:"
---
Path-manipulation workload, identical in all six languages. Repeat 170,000
times over one fixed segment list:

```text
var / log / cp3 / service / events-2026-10-23.log
```

1. `join` the segments
2. `normalize` the joined path
3. `basename` the joined path
4. `extname` the joined path
5. fold the four string lengths and the first character of the joined path,
   basename and extension into the running checksum

One line, one integer: `425577`.

Only lengths and first characters are folded. The path separator is one
character on both Windows and POSIX, so the checksum is identical on every
supported platform even though the separator itself differs.

## Language notes

- cpp: `std::filesystem::path` construction, `lexically_normal`, `filename`
  and `extension`.
- rust: `std::path::Path` / `PathBuf` with `join`, `file_name` and
  `extension`.
- go: `path/filepath.Join`, `Clean`, `Base` and `Ext`.
- js: `node:path` `join`, `normalize`, `basename` and `extname`.
- python: `os.path.join`, `normpath`, `basename` and `splitext`.
- cp3: `std/path` `join`, `normalize`, `basename` and `extname`.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o path-join.exe main.cpp
./path-join.exe

# rust
rustc -O main.rs -o path-join.exe
./path-join.exe

# go
go build -o path-join.exe main.go
./path-join.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/path-join/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/path-join/cp3/src/index.cp3
```

The oracle value is re-derived by `../../runner/oracle.py` (`path_join_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only path-join`.

## Results

_Updated 2026-12-03T23:45:44 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ path-join  expected = 425577 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  go          74.81    70.85   442.0  103.6  1.90x faster     12.1     1768
  cp3         142.4    141.3   371.5   44.0      baseline      6.1      562
  rust        205.4    202.8   372.9   24.0  1.44x slower      4.3      841
  java        321.2    306.9   386.9    7.0  2.26x slower    149.2        1
  js          426.3    403.0   485.9    5.6  2.99x slower     42.3        -
  cpp         505.0    498.9   609.0    6.4  3.55x slower      4.5       33
  python      821.3    784.4   949.5    6.1  5.77x slower     11.2        -
    ✓  output verified: 7/7 match oracle '425577'

gate: BIG WARN (fix this): path-join: cp3 142 ms is 1.90x go (75 ms), tripwire 1.00x
```
