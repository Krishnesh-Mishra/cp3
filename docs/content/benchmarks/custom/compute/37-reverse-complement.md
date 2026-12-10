---
title: "reverse-complement"
description: "Generate LEN = 200000 bases as codes 0..3 into an i64 array seq[]: base order is a=0, c=1, g=2, t=3, and code next % 4 comes from one step of an xorshift64 stream seeded with..."
---
Generate `LEN = 200000` bases as codes `0..3` into an i64 array `seq[]`:
base order is `a=0, c=1, g=2, t=3`, and code `next % 4` comes from one
step of an xorshift64 stream seeded with `31337`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, 64-bit unsigned, advanced
once per base). The complement of a code is `comp = 3 - code`
(a\<->t, c\<->g for this order).

The reverse-complement is then folded in a single hand-written reverse
pass: for `pos` from `LEN-1` down to `0`, let `c = comp(seq[pos])`
(i.e. `3 - seq[pos]`), fold `total = (total * 31 + c) % 65521`, and
count that complement base in `counts[4]` in the same pass. After the
pass, fold the counts in order `0..3`:
`total = (total * 31 + (counts[i] % 65521)) % 65521` for each `i`. The
complement counts end `[49940, 49808, 49886, 50366]`. The actual
complemented text is not printed; the checksum is the output. Every
entry uses hand loops only for the generation, complement, reverse
order and folds: no library reverse-complement or string-reverse
mechanism is used, and the standard library is used only for plain
arrays and output. No external packages.

Constants: `LEN = 200000`, `MOD = 65521`, seed `31337`.

Deviations: only storage-width and stream plumbing differs by language.
cp3, C++, Rust, Go, Java and Goose hold `seq` (values `0..3`) and
`counts` in 64-bit integer arrays; JavaScript holds them in an
`Int32Array` (every stored value fits) and Python in a plain list of
ints. The xorshift64 state is unsigned 64-bit everywhere it exists:
Java keeps the bit pattern in a signed `long`, using the logical right
shift (`>>>`) and `Long.remainderUnsigned(state, 4)`; JavaScript keeps
it in a `BigInt` with an explicit 64-bit mask and converts `state % 4n`
with `Number(...)`; Python masks to 64 bits explicitly; cp3 converts
with `parseTo<i64>(state % 4)` and Goose with `(state % 4) as i64`.
Rust and C++ cast indices to `usize`/`size_t` for indexing, and cp3 and
Goose fill their dynamic arrays by pushing. The generation, complement
mapping, reverse order, counts and folds are otherwise identical.

Expected stdout (2 lines): `200000` then `41347`.
Run: `python benchmarks/runner/run_benchmark.py --only reverse-complement`

## Results

_Updated 2026-12-09T15:34:54 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * reverse-complement  expected = 200000
41347 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        21.49    18.93   274.6  139.9  7.58x faster      5.8      839
  goose       21.49    14.48   179.1  129.8  7.58x faster      3.5       57
  go          21.87    20.50   480.6  152.2  7.44x faster      6.3     1751
  cpp         49.86    36.45   167.7   85.3  3.26x faster      3.7       21
  java        118.2    108.3   125.2    7.2  1.38x faster     39.3        1
  js          162.4    157.3   164.2    2.2  1.00x faster     41.3        -
  cp3         162.8    16.54   165.7   74.2      baseline     10.2      526
  python      201.3    201.3   223.0    6.0  1.24x slower     13.9        -
    +  output verified: 8/8 match oracle '200000\n41347'

gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 3.26x cpp (50 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 7.58x rust (21 ms), tripwire 1.20x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 7.44x go (22 ms), tripwire 1.00x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 1.00x js (162 ms), tripwire 1.00x
gate: BIG WARN (fix this): reverse-complement: cp3 163 ms is 1.38x java (118 ms), tripwire 1.00x
```
