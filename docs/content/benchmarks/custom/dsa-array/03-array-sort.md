---
title: "array-sort"
description: "Both rows generate 12,000 sentences by shuffling the five words in “India is a Great Country.” Each swap advances the Fibonacci sequence and uses the next term to choose a..."
---
Both rows generate 12,000 sentences by shuffling the five words in “India is a Great Country.” Each swap advances the Fibonacci sequence and uses the next term to choose a word. Keeping the terms modulo 60 produces the same swaps as exact Fibonacci integers because 60 is divisible by each shuffle modulus from 2 through 5.

Each entry joins the sentences with spaces, lowercases the text, drops spaces and maps the letters from 1 through 26 into 240,000 integer keys. CP3 uses native `i32` keys and calls `sort((a, b) => a < b)` or `parallelSort((a, b) => a < b)`.

Both rows print the key count and a rolling checksum of the sorted sequence. The expected output is 240,000 keys and checksum 25,016. The runner launches each entry once before recording samples. The recorded wall time includes process startup, text generation, sorting and any worker startup.

```powershell
python benchmarks/runner/run_benchmark.py --only array-sort,array-parallel-sort
```

## Results

_Updated 2026-12-03T23:53:46 by `python benchmarks/runner/run_benchmark.py --reps 10 --seconds 10`._

```text
  ◆ array-sort  expected = 240000
25016 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  ─────────────────────────────────────────────────────────────────────────
  rust        14.05    11.82   16.38   11.5  2.03x faster      7.8      861
  goose       19.42    17.22   25.19   12.9  1.47x faster      6.6       62
  go          20.52    18.54   35.13   22.3  1.39x faster      9.9     1784
  cpp         22.74    21.62   30.30   10.5  1.25x faster      6.2       44
  cp3         28.53    26.58   202.5  117.5      baseline      9.9      552
  js          86.46    77.79   102.9   10.3  3.03x slower     45.6        -
  java        124.7    122.6   140.0    4.0  4.37x slower     48.4        3
  python      193.2    172.3   270.9   13.5  6.77x slower     24.6        -
    ✓  output verified: 8/8 match oracle '240000\n25016'

gate: BIG WARN (fix this): array-sort: cp3 29 ms is 1.25x cpp (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-sort: cp3 29 ms is 2.03x rust (14 ms), tripwire 1.20x
gate: BIG WARN (fix this): array-sort: cp3 29 ms is 1.39x go (21 ms), tripwire 1.00x
```
