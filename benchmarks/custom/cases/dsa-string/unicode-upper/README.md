# unicode-upper - hand upper-case mapping over a Latin-1 code array

Generate `LEN = 200000` codes into an `i64` array from xorshift64 seeded
with `777777` (`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`, unsigned
64-bit), taking `code = next % 256` for each state, so codes are in
`0..255` (the Latin-1 range). Then repeat `PASSES = 4` passes over the
array. Each pass computes the hand-written `upper(c)` mapping below, counts
the codes it changes, and folds into one running `total` (`MOD = 65521`,
starting at `0`, carried across passes):

```text
changed = 0
for c in codes:
    up = upper(c)
    if up != c: changed = changed + 1
    total = (total * 31 + up) % MOD
total = (total * 31 + changed) % MOD
```

No entry calls a library upper-case conversion (`toUpperCase` /
`toUpper` / `to_uppercase`, `str.upper`, or similar) anywhere: the mapping
is the same hand-written `upper()` function in every entry, and the fold
reads only the integer codes. With this seed 43,486 codes change on every
pass (20,276 in `97..122` and 23,210 in `224..254` excluding 247).

## Mapping table

| Code `c` | `upper(c)` | Meaning |
|----------|------------|---------|
| 97..122 | `c - 32` (65..90) | `a`..`z` -> `A`..`Z` |
| 224..246 | `c - 32` (192..214) | `à`..`ö` -> `À`..`Ö` |
| 247 | 247 (unchanged) | `÷` has no upper-case form; excluded explicitly (`c - 32` would wrongly give 215, `×`) |
| 248..254 | `c - 32` (216..222) | `ø`..`þ` -> `Ø`..`Þ` |
| 255 | 255 (unchanged) | `ÿ` -> `Ÿ` adaptation, see Deviations |
| all other codes (0..96, 123..223, 247, 255) | `c` (unchanged) | includes 215 `×` and 223 `ß` |

Expected stdout (2 lines): `200000` then `60754`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only unicode-upper`

## Deviations

- Code-range adaptation (deliberate, identical in every entry): the text
  is a byte-range code array (`0..255`), so full Unicode case mapping does
  not apply. In particular 255 `ÿ` maps to itself here, not to 376 `Ÿ`
  (U+0178), whose code lies outside the array's code range; 223 `ß` is
  likewise unchanged (its full upper-case form is `SS` / U+1E9E). The
  table above is the complete, exact mapping for this benchmark.
- xorshift64 is unsigned 64-bit arithmetic. Java `long` is signed, so its
  entry uses `>>>` for the `>> 7` step and `Long.remainderUnsigned` for
  `% 256`; JavaScript uses masked `BigInt` for the stream (its bitwise
  operators are 32-bit) and converts each code (`0..255`) to a plain
  number; Python masks its left shifts to 64 bits. These spell the same
  unsigned arithmetic in each language's integer model.
- Goose stores the codes in a flat `i64` array (it has no other array
  form needed here); generation, `upper()`, the per-pass fold and the
  output are otherwise identical, with the loop bounds spelled as literals
  as in the other Goose entries.
