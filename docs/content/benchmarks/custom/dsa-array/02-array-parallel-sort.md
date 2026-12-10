---
title: "array-parallel-sort"
description: "This row uses the same input and checksum as array-sort, with a dedicated per-language entry in this folder for each language (cp3, C++, Rust, Go, Java, JavaScript, Python and..."
---
This row uses the same input and checksum as array-sort, with a dedicated per-language entry in this folder for each language (cp3, C++, Rust, Go, Java, JavaScript, Python and Goose). Each entry parallel-sorts the same 240,000 integer keys: cp3 calls `parallelSort()`, and the other entries sort the two halves concurrently and merge them.

Both rows print the key count and a rolling checksum of the sorted sequence. The expected output is 240,000 keys and checksum 25,016. The runner launches each entry once before recording samples. The recorded wall time includes process startup, text generation, sorting and any worker startup.

```powershell
python benchmarks/runner/run_benchmark.py --only array-parallel-sort
```

## Results

_Updated 2026-12-09T17:17:18 by `python benchmarks/runner/run_benchmark.py --only array-parallel-sort --reps 1`._

```text
  * array-parallel-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       19.84    19.84   19.84    -  9.95x faster      8.7       62
  rust        34.60    34.60   34.60    -  5.70x faster      6.9      860
  go          41.21    41.21   41.21    -  4.79x faster      9.0     1784
  cpp         114.6    114.6   114.6    -  1.72x faster      6.5       44
  cp3         197.4    197.4   197.4    -      baseline      9.9      868
  js          301.0    301.0   301.0    -  1.52x slower     60.8        -
  java        362.5    362.5   362.5    -  1.84x slower     49.4        2
  python     1355.2   1355.2  1355.2    -  6.86x slower     27.2        -
    +  output verified: 8/8 match oracle '240000\n25016'

gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 1.72x cpp (115 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 5.70x rust (35 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-parallel-sort: cp3 197 ms is 4.79x go (41 ms), tripwire 1.00x
```
