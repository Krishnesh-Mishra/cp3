---
title: "map-filter-reduce"
description: "Base array: N = 1000000 i64 values from xorshift64 with seed 12345 (y ^= y << 13; y ^= y >> 7; y ^= y << 17), each value next % 1000. Then repeat 4 passes, each pass running..."
---
Base array: `N = 1000000` i64 values from xorshift64 with seed `12345`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`), each value `next % 1000`.
Then repeat 4 passes, each pass running three separate stages:

- `mapped = mapArr(base, x => x * 3 + 1)`
- `filtered = filterArr(mapped, x => (x % 7) < 3)`
- `reduced = reduceArr(filtered, 0, (acc, x) => (acc * 31 + x) % 65521)`
- `total = (total * 31 + reduced) % 65521` (starting from `total = 0`)

`mapArr`, `filterArr` and `reduceArr` are hand-written in every entry as
plain explicit loops that call the callback once per element. Map and
filter each materialize a brand-new array; the stages are never fused
into one loop, and no library map/filter/reduce helper implements any
stage. The callbacks capture nothing and are passed as arguments at
every stage, with the same signatures everywhere.

Expected stdout (2 lines): `1000000` then `39277`.
Run: `python benchmarks/runner/run_benchmark.py --only map-filter-reduce`

## Language notes / deviations

- The callback is passed in each language's ordinary function-value
  form: cp3 typed function parameters `(x: i64) => i64` /
  `(x: i64) => bool` / `(acc: i64, x: i64) => i64`; C++ template
  parameters; Rust generic `Fn` parameters; Go `func` values; Java
  `@FunctionalInterface` interfaces (`MapFn`/`FilterFn`/`ReduceFn`);
  JS/Python closures.
- Goose has no storable function values, so its three callbacks are
  named fns (`map_fn`, `keep_fn`, `reduce_fn`) bound compile-time to
  the generic `F` parameter of each hand-written helper. The helpers
  still take the callback at the call site and call it per element.
- xorshift64 is unsigned 64-bit everywhere it exists. Java has no
  unsigned `long`, so it keeps the same bit pattern in a signed
  `long` (`>>>` for the right shift) and takes the unsigned remainder;
  JS generates the base array with masked `BigInt` u64 arithmetic and
  stores plain numbers afterwards; Python masks to 64 bits after each
  left shift. The generated values are identical.
- Java arrays are fixed-size, so `filterArr` fills a full-size buffer
  and returns a new array trimmed to the survivor count; every other
  entry appends to a fresh growable array. Map allocates a new array
  of the input length everywhere a sized array is the idiom.
- cp3 index counters in the helpers are `usize` (the type of
  `.length`); the generation and pass counters are `i64`.

## Results

_Updated 2026-12-09T15:01:21 by `python benchmarks/runner/run_benchmark.py --only map-filter-reduce --reps 3`._

```text
  * map-filter-reduce  expected = 1000000
39277 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       60.27    57.95   232.5   85.6  3.84x faster     23.0       57
  cpp         75.35    65.46   226.9   73.8  3.07x faster     24.7       21
  rust        76.67    71.79   371.0   99.0  3.02x faster     24.0      839
  go          83.93    77.30   748.4  127.2  2.76x faster     67.0     1751
  java        176.3    172.5   179.9    2.1  1.31x faster    122.5        2
  cp3         231.3    77.91   240.2   49.8      baseline     30.0      527
  js          339.0    338.8   349.2    1.7  1.47x slower    153.1        -
  python     1299.4   1238.1  1362.9    4.8  5.62x slower    123.6        -
    +  output verified: 8/8 match oracle '1000000\n39277'

gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 3.07x cpp (75 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 3.02x rust (77 ms), tripwire 1.20x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 2.76x go (84 ms), tripwire 1.00x
gate: BIG WARN (fix this): map-filter-reduce: cp3 231 ms is 1.31x java (176 ms), tripwire 1.00x
```
