# fasta - deterministic FASTA generation checksum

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only fasta`

Deviations: none in workload, constants, generation or folding. Only the
unsigned-64 spellings differ, as each language requires: Java uses
`Long.remainderUnsigned` and `>>>` (a signed `%` would go negative once the
state's top bit is set), JavaScript masks a `BigInt` state to 64 bits and
converts the residue back to a plain number, and every other entry uses its
native unsigned 64-bit integer. Goose stores the codes in flat `i64[>..]`
arrays, the same values the other entries store in their plain arrays.
