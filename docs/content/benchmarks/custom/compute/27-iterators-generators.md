---
title: "iterators-generators"
description: "Three hand-written iterator objects, all consumed by explicit while (hasNext()) loops (no built-in iterator or generator mechanism is the measured protocol in any entry). Every..."
---
Three hand-written iterator objects, all consumed by explicit
`while (hasNext())` loops (no built-in iterator or generator mechanism is
the measured protocol in any entry). Every element, in this order, does
`consumed += 1` and folds into the running total with
`total = (total * 31 + (v % 65521)) % 65521`, starting from
`consumed = 0`, `total = 0`.

## Protocol

- `ArrayIter { arr, index, limit }` - `hasNext()` is `index < limit`;
  `next()` returns `arr[index]`, then increments `index`.
- `FibIter { a, b, left }` - `hasNext()` is `left > 0`. State starts at
  `a = 0`, `b = 1`, `left = COUNT`. `next()` returns the current `a`
  (first values `0, 1, 1, 2, 3, 5, ...`), then sets
  `(a, b) = (b, (a + b) % 1000003)` and decrements `left`.
- `RangeIter { cur, step, end }` - `hasNext()` is `cur < end`; `next()`
  returns `cur`, then adds `step` to `cur`.

## Workload

1. **Array** (`N = 500000`): fill an array from an xorshift64 stream seeded
   with `12345` (`x ^= x << 13; x ^= x >> 7; x ^= x << 17` on a 64-bit
   state), taking `value = next % 100000` per element. Consume it with an
   `ArrayIter` over the whole array.
2. **Fibonacci** (`COUNT = 100000`): consume a `FibIter` with
   `left = 100000`.
3. **Range** (`cur = 0`, `step = 7`, `end = 1000000`): consume a
   `RangeIter`; it yields `0, 7, ..., 999999` (142,858 values).

Constants shared by every entry: `MOD = 65521`, Fibonacci modulus
`1000003`, seed `12345`.

Expected stdout (2 lines):

```
742858
28501
```

Run: `python benchmarks/runner/run_benchmark.py --only iterators-generators`

## Deviations

The workload, constants, iterator fields, `next`/`hasNext` logic, loops,
folds and output are identical in every entry. Only spellings forced by
each language differ:

- **Rust** spells the predicate `has_next` (snake_case). The iterators do
  not implement the `Iterator` trait and no iterator adapters are used.
- **Go** uses pointer-receiver methods and `for hasNext()` loops; no
  range-over-func.
- **Goose** has no classes or methods, so iterator state lives in plain
  structs and the protocol is free functions (`array_has_next`,
  `array_next`, `fib_has_next`, `fib_next`, `range_has_next`,
  `range_next`) taking a reference (`T&`) to the state. Goose also
  requires a resizable field to be a struct's final field, so its
  `ArrayIter` declares `arr` last (as a reference slice,
  `i64[>..]&`, bound by reference with no copy); the fields and logic
  are otherwise the same.
- **JavaScript** uses `BigInt` only inside the xorshift64 generation
  (64-bit shifts); iterator state, values and the fold are plain numbers,
  exact well below 2^53. No generator functions.
- **Java** keeps the xorshift state in a signed `long` bit pattern,
  using `>>>` and `Long.remainderUnsigned` for the generation step.
- **C++** stores `arr` as a pointer to the vector's data and **Rust** as
  a slice reference; both refer to the generated array without copying,
  as the slice/array references in the other entries do.

## Results

_Updated 2026-12-09T15:02:59 by `python benchmarks/runner/run_benchmark.py --only iterators-generators --reps 3`._

```text
  * iterators-generators  expected = 742858
28501 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       22.42    21.41   160.0  117.3  7.91x faster      8.2       57
  cpp         33.53    23.84   174.4  109.1  5.29x faster      8.5       20
  rust        34.00    32.44   312.0  127.6  5.22x faster      8.1      839
  go          41.00    28.83   779.7  151.9  4.33x faster     11.1     1752
  java        103.0    76.36   105.9   17.1  1.72x faster     41.8        1
  js          157.1    155.8   180.1    8.3  1.13x faster     63.1        -
  cp3         177.4    25.17   188.2   70.0      baseline     14.4      528
  python      410.9    379.1   428.0    6.1  2.32x slower     32.5        -
    +  output verified: 8/8 match oracle '742858\n28501'

gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 5.29x cpp (34 ms), tripwire 1.20x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 5.22x rust (34 ms), tripwire 1.20x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 4.33x go (41 ms), tripwire 1.00x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 1.13x js (157 ms), tripwire 1.00x
gate: BIG WARN (fix this): iterators-generators: cp3 177 ms is 1.72x java (103 ms), tripwire 1.00x
```
