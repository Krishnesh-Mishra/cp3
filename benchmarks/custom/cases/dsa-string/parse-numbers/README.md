# parse-numbers - hand parse and format, integer thousandths

Generate 200,000 number strings as code arrays (char codes, not host
strings) from a xorshift64 stream seeded with 1357
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`, three draws per entry in
order): sign draw `next % 4` (negative iff 0), integer-part draw
`next % 100000` (0..99999, decimal digits with no leading zeros except
the value 0 itself, which is `"0"`), fraction draw `next % 1000`
(exactly three fractional digits, zero-padded). The form is optional
`-` (45), integer digits, `.` (46), three fraction digits; all entries
are stored before anything is measured.

Then, per entry in generation order (interleaved, one entry fully
before the next), fold three hand-written results into the running
total modulo 65521:

1. `parseIntHand`: signed integer part only, stopping at `.`; fold
   `total = (total * 31 + ((v % 65521) + 65521) % 65521) % 65521`.
2. `parseThousandthsHand`: integer thousandths
   `sign * (intPart * 1000 + frac)` (e.g. `007` contributes 7); same fold.
3. `formatBack`: format that thousandths value back to codes by
   hand divmod - `-` iff the value is negative, integer digits via a
   reversed buffer, `.`, three zero-padded fraction digits - and fold
   every produced code the same way.

All parsing and number-to-string work is hand-written over the code
arrays in every entry: digits are accumulated by `v * 10 + (code - 48)`
and produced by `% 10` / `/ 10` divmod into a reversed buffer. No
library string-to-number or number-to-string conversion (no
`parseInt`/`parseFloat`, `strconv`, `toString`, `std::to_string`, ...)
is used for generation, parsing or formatting, and decimals are never
parsed as floats - integer thousandths keep every entry exact. The
only conversions of built-in values are the house narrowing of RNG
draws (JavaScript `Number(...)` on `BigInt` draws, cp3
`parseTo<i64>(...)` on `u64` draws, Goose `as i64`, Java
`Long.remainderUnsigned` on the signed-long bit pattern of the u64
state); final printing of the two output lines is outside the measure.

Expected stdout (2 lines): `200000` then `61894`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only parse-numbers`

Deviations: Goose stores all codes in one flat array with a start
offset and length per entry (it has no nested dynamic code arrays in
this shape) and passes each entry to the same hand functions as a
slice; the algorithms are otherwise identical.
