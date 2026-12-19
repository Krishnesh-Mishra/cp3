# sieve - odd-only Sieve of Eratosthenes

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only sieve`
