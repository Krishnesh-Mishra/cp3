---
title: "sieve"
description: "Compute the primes up to N = 5000000 with an odd-only Sieve of Eratosthenes. Every entry keeps the same iscomposite array of N + 1 integer flags (0 = prime candidate, 1 =..."
---
Compute the primes up to `N = 5000000` with an odd-only Sieve of
Eratosthenes. Every entry keeps the same `is_composite` array of
`N + 1` integer flags (0 = prime candidate, 1 = composite), with
`is_composite[0] = is_composite[1] = 1`. The sieve loop runs over odd
`i` only: while `i * i <= N`, if `is_composite[i] == 0`, mark every
`j = i * i, i * i + 2i, ... <= N` composite. Then count `pi`, the
number of `i` in `2..N` with `is_composite[i] == 0` (so
`is_composite[2] = 0` counts the prime 2), and fold the primes into
`total = (total * 31 + (i % 65521)) % 65521` over the same range in a
second pass. The sieve is hand-written in every entry; no library
prime functions are used, and only basic integer arrays and output are
used from each standard library.

Deviation from a literal "init 0, mark odd multiples only" reading:
that marking never touches even numbers, so every even number above 2
would survive as a false prime (pi would be 2848512, not 348513).
Every entry therefore marks the even numbers from 4 up composite up
front, which is the standard odd-only handling of evens; the sieve,
count and fold loops are otherwise exactly as described. Storage
widths only: cp3, C++, Rust, Go, Java and Goose hold the flags in
64-bit integer arrays, JavaScript in an `Int32Array` and Python in a
plain list of integer 0/1 values; the stored values and arithmetic are
the same everywhere. CP3 and Goose fill the array by pushing zeros
(their dynamic-array initialisation), and Rust casts indices to
`usize` for indexing.

Expected stdout (2 lines): `348513` then `58728`.
Run: `python benchmarks/runner/run_benchmark.py --only sieve`

## Results

_Updated 2026-12-09T14:34:54 by `python benchmarks/runner/run_benchmark.py --only sieve --reps 3`._

```text
  * sieve  expected = 348513
58728 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          71.14    66.43   565.0  122.3  2.98x faster     45.3     1750
  cpp         109.3    96.82   183.5   36.1  1.94x faster     42.9       20
  js          133.2    115.8   182.5   24.0  1.59x faster     57.5        -
  goose       134.0    120.4   193.3   26.0  1.58x faster     42.5       57
  java        184.6    139.4   204.0   18.8  1.15x faster     77.5        1
  rust        199.3    146.6   415.0   56.1  1.06x faster     42.8      839
  cp3         211.7    109.7   243.2   37.1      baseline     44.2      542
  python      583.1    529.1   696.9   14.2  2.75x slower     49.3        -
    +  output verified: 8/8 match oracle '348513\n58728'

gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.94x cpp (109 ms), tripwire 1.20x
gate: WARN sieve: cp3 212 ms is 1.06x rust (199 ms), watch 1.05x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 2.98x go (71 ms), tripwire 1.00x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.59x js (133 ms), tripwire 1.00x
gate: BIG WARN (fix this): sieve: cp3 212 ms is 1.15x java (185 ms), tripwire 1.00x
```
