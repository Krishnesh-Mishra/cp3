---
title: "date-format"
description: "Date/time workload, identical in all five participating languages. Construct one instant from the fixed epoch millisecond value 1700000000000 (2023-11-14T22:13:20Z), add k %..."
---
Date/time workload, identical in all five participating languages. Construct
one instant from the fixed epoch millisecond value `1700000000000`
(`2023-11-14T22:13:20Z`), add `k % 3600` seconds for iteration `k`, and build
the UTC spelling manually:

```text
YYYY-MM-DDTHH:MM:SS
```

The formatted string is exactly 19 ASCII characters. Fold each character with
the fixed weights `0`-`9` -> 0-9, `-` -> 10, `T` -> 11, `:` -> 12, then add
the string length and the fixed difference between the two dates
(`1700000123456 - 1700000000000 = 123456`):

```text
checksum = (checksum * 31 + char_sum + 19 + 123456) % 1000003
```

One line, one integer: `796897`.

The date is never formatted through a locale-aware API. Every entry formats
the numeric UTC fields itself, so the output is machine- and locale-independent.

## Language notes

- cpp: `std::chrono::system_clock` + `gmtime_s` / `gmtime_r` + `snprintf`.
- go: `time.UnixMilli(...).UTC()` + `fmt.Sprintf`.
- js: `new Date(ms)` + `getUTC*` getters + `padStart`.
- python: `datetime.fromtimestamp(..., timezone.utc)` + f-string fields.
- cp3: `std/date` `Date.fromISOString` / `addSeconds` / `diffMs`; the landed
  `getFullYear`/`getMonth`/... getters are documented as UTC, so they match
  the other entries without a timezone conversion.
- rust: **omitted** - Rust `std` has no timezone-aware date formatter and no
  calendar-field API; adding `chrono` would compare a dependency, not `std`.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o date-format.exe main.cpp
./date-format.exe

# go
go build -o date-format.exe main.go
./date-format.exe

# js
node main.mjs

# python
python main.py

# cp3
build/bin/cp3c.exe build benchmarks/cases/date-format/cp3/src/index.cp3
build/bin/cp3c.exe run benchmarks/cases/date-format/cp3/src/index.cp3
```

The oracle value is re-derived by `../../runner/oracle.py`
(`date_format_checksum`):

```bash
python benchmarks/runner/oracle.py
```

Rerun the tier with `python benchmarks/runner/run_benchmark.py --only date-format`.

## Results

_Updated 2026-12-03T23:45:55 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ date-format  expected = 796897 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  cp3         24.36    23.70   193.8  121.8      baseline      6.0      551
  cpp         27.49    24.82   89.27   56.8  1.13x slower      4.8       51
  go          31.27    28.32   397.7  170.6  1.28x slower      7.4     1815
  js          89.67    86.47   99.65    4.7  3.68x slower     40.8        -
  java        127.8    110.6   156.7   11.9  5.25x slower     55.1        2
  python      202.3    192.2   234.6    6.8  8.30x slower     11.3        -
    ✓  output verified: 6/6 match oracle '796897'
```
