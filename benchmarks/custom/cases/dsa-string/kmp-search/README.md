# kmp-search - hand-written KMP prefix function and scan

Generate a text of `LEN = 500000` codes 0..3 (written `a`..`d`) from an
xorshift64 stream seeded with `86420` (`y = x; y ^= y << 13; y ^= y >> 7;
y ^= y << 17`), taking each code as the next stream value mod 4. Then draw
the pattern from the same, continuing stream (no reseed): `PATLEN = 16`
codes, each the next stream value mod 4. Plant the pattern into the text
by overwriting, at positions `1000`, `100000`, `250000` and `499000`,
the 16 text codes starting there with the pattern codes, so at least
those four occurrences exist (a random length-16 pattern over a 4-code
alphabet would otherwise almost surely occur nowhere).

Every entry uses the same hand-written KMP, with no library search,
`indexOf`/`find`-style substring search or KMP anywhere. First the prefix
function `pi[]` for the pattern: `pi[0] = 0`, `k = 0`, and for `i` in
`1..PATLEN-1`: while `k > 0` and `pattern[k] != pattern[i]`, set
`k = pi[k-1]`; if `pattern[k] == pattern[i]`, increment `k`; then
`pi[i] = k`. The `pi` values are folded into the running total first, one
by one: `total = (total * 31 + pi[i]) % 65521`. Then a single scan of the
text: `j = 0` (matched length); for `i` in `0..LEN-1`: while `j > 0` and
`text[i] != pattern[j]`, set `j = pi[j-1]`; if `text[i] == pattern[j]`,
increment `j`; if `j == PATLEN`, record a match at `i - PATLEN + 1`:
`count += 1`, `total = (total * 31 + ((i - PATLEN + 1) % 65521)) % 65521`,
and `j = pi[j-1]` so overlapping occurrences are counted. After the scan
the count is folded the same way: `total = (total * 31 + count) % 65521`.

The text, pattern and `pi` are plain integer-code arrays in every entry
(codes 0..3, never character strings) and the generation, planting,
prefix function, scan and folds are step-for-step identical. Unavoidable
differences only: Java keeps the stream in a signed `long` bit pattern
(`>>>` shift and `Long.remainderUnsigned`), JavaScript and Python mask
the stream explicitly to 64 bits (`BigInt` in JavaScript), and Goose
holds its flat `i64` arrays as push-built lists, including the four plant
positions.

Constants: `LEN = 500000`, `PATLEN = 16`, `MOD = 65521`, seed `86420`.

Expected stdout (2 lines): `4` then `48080`.
Run: `python benchmarks/custom/runner/run_benchmark.py --only kmp-search`
