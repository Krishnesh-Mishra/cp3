# reverse-complement - complement in reverse order, checksum only

Generate `LEN = 200000` bases as codes `0..3` into an i64 array `seq[]`:
base order is `a=0, c=1, g=2, t=3`, and code `next % 4` comes from one
step of an xorshift64 stream seeded with `31337`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, 64-bit unsigned, advanced
once per base). The complement of a code is `comp = 3 - code`
(a<->t, c<->g for this order).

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
Run: `python benchmarks/custom/runner/run_benchmark.py --only reverse-complement`
