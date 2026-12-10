---
title: "fasta"
description: "Build three 250,000-residue segments as arrays of residue codes ('a' + code, code 0..25) and fold every code into total = (total 31 + code) % 65521, in ONE, THREE, TWO order...."
---
Build three 250,000-residue segments as arrays of residue codes
(`'a' + code`, code 0..25) and fold every code into
`total = (total * 31 + code) % 65521`, in ONE, THREE, TWO order. This is a
deterministic adaptation of the FASTA benchmark: no library random
generator is used anywhere. Every entry drives one hand-written
xorshift64 stream seeded with `12345`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, wrapping modulo 2^64), advancing
it exactly once per generated residue in segments ONE and TWO.

Segments (constants: `SEG_LEN = 250000`, `MOD = 65521` for every entry):

- ONE: 250,000 random letters, `code = next % 26` from the stream.
- THREE: 250,000 residues repeating the 10-letter pattern `"acgtacgtac"`,
  i.e. codes `0, 2, 6, 19, 0, 2, 6, 19, 0, 2` (`a=0, c=2, g=6, t=19`) in
  that exact order, `pattern[i % 10]`. The stream does not advance.
- TWO: 250,000 weighted letters over `"acgt"` only, drawn from the same
  stream after ONE: `r = next % 100`, then `r < 30 -> a (0)`,
  `r < 50 -> c (2)`, `r < 70 -> g (6)`, else `t (19)`
  (weights a=30, c=20, g=20, t=30).

Each segment is built as a char-code array, then folded residue by residue
in segment order ONE, THREE, TWO. Folding also counts the residues of each
segment (250,000 each); the first output line is the sum of the three
counts. The FASTA text itself is not printed - the checksum is the output,
and the counts plus the fold make the checksum sensitive to the stream,
the pattern phase and the weighted thresholds.

Expected stdout (2 lines): `750000` then `1919`.
Run: `python benchmarks/runner/run_benchmark.py --only fasta`

Deviations: none in workload, constants, generation or folding. Only the
unsigned-64 spellings differ, as each language requires: Java uses
`Long.remainderUnsigned` and `>>>` (a signed `%` would go negative once the
state's top bit is set), JavaScript masks a `BigInt` state to 64 bits and
converts the residue back to a plain number, and every other entry uses its
native unsigned 64-bit integer. Goose stores the codes in flat `i64[>..]`
arrays, the same values the other entries store in their plain arrays.

## Results

_Updated 2026-12-09T15:26:50 by `python benchmarks/runner/run_benchmark.py --only fasta --reps 3`._

```text
  * fasta  expected = 750000
1919 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  rust        17.05    15.66   275.5  145.6  9.89x faster      5.8      840
  goose       17.26    16.38   113.9  114.0  9.77x faster      6.3       57
  go          20.24    18.84   683.7  159.2  8.33x faster      8.8     1752
  cpp         22.49    22.40   188.4  123.2  7.50x faster      6.3       21
  java        94.08    76.25   102.2   14.6  1.79x faster     41.3        1
  js          159.8    158.3   168.7    3.5  1.05x faster     61.1        -
  cp3         168.6    28.54   384.4   92.5      baseline     14.3      528
  python      321.2    309.7   346.8    5.8  1.91x slower     20.8        -
    +  output verified: 8/8 match oracle '750000\n1919'

gate: BIG WARN (fix this): fasta: cp3 169 ms is 7.50x cpp (22 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 9.89x rust (17 ms), tripwire 1.20x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 8.33x go (20 ms), tripwire 1.00x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 1.05x js (160 ms), tripwire 1.00x
gate: BIG WARN (fix this): fasta: cp3 169 ms is 1.79x java (94 ms), tripwire 1.00x
```
