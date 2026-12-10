---
title: "file-roundtrip"
description: "Filesystem workload, identical in all six languages. Build one fixed 4,096-byte payload by repeating the 64-byte seed"
---
Filesystem workload, identical in all six languages. Build one fixed 4,096-byte
payload by repeating the 64-byte seed

```text
0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
```

then repeat 200 times:

1. write the payload to one fixed file in the OS temp directory
2. read the whole file back
3. stat the file
4. fold the read length, byte sum, first byte, last byte, `size`, `isFile`
   and `isDirectory` into the running checksum

One line, one integer: `698140`.

The file is removed at the end of the run. The payload and path are fixed, so
the output is deterministic and identical across languages and machines.

## Language notes

- cpp: `std::ofstream` / `std::ifstream` plus `std::filesystem::stat`.
- rust: `std::fs::write` / `std::fs::read` plus `std::fs::metadata`.
- go: `os.WriteFile` / `os.ReadFile` plus `os.Stat`.
- js: `fs.writeFileSync` / `fs.readFileSync` / `fs.statSync`.
- python: `open(..., "wb")` / `open(..., "rb")` plus `os.stat`.
- cp3: `std/fs` `writeFileSync` / `readFileSync` / `statSync`, with
  `std/os` `tmpdir()` and `std/path` `join()` to build the temp path.

The stat booleans are folded as `1`/`0`, so a language that returned different
metadata would print a different number.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o file-roundtrip.exe main.cpp
./file-roundtrip.exe

# rust
rustc -O main.rs -o file-roundtrip.exe
./file-roundtrip.exe

# go
go build -o file-roundtrip.exe main.go
./file-roundtrip.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/file-roundtrip/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/file-roundtrip/cp3/src/index.cp3
```

The oracle value is re-derived by `../../runner/oracle.py`
(`file_roundtrip_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only file-roundtrip`.

## Results

_Updated 2026-12-03T23:45:12 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ file-roundtrip  expected = 698140 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms   CV%        vs cp3  RSS MiB  bin KiB
  ────────────────────────────────────────────────────────────────────────
  java        225.3    212.2   251.2   5.6  1.46x faster     43.6        2
  rust        286.5    241.6   636.3  38.6  1.15x faster      4.9      842
  go          302.1    279.4   715.1  37.6  1.09x faster      8.0     1900
  cp3         329.9    282.9   928.0  51.0      baseline      9.6     1382
  js          350.0    332.9   391.4   4.7  1.06x slower     40.8        -
  python      408.3    382.6   510.3  10.9  1.24x slower     13.9        -
  cpp         452.3    412.5   732.8  20.0  1.37x slower      5.3       35
    ✓  output verified: 7/7 match oracle '698140'

gate: WARN file-roundtrip: cp3 330 ms is 1.15x rust (286 ms), watch 1.05x
gate: BIG WARN (fix this): file-roundtrip: cp3 330 ms is 1.09x go (302 ms), tripwire 1.00x
gate: BIG WARN (fix this): file-roundtrip: cp3 330 ms is 1.46x java (225 ms), tripwire 1.00x
```
