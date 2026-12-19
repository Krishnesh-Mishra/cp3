# char-iteration - three hand-written iteration styles over a code array

Generate a text-like array of `LEN` codes, then walk it three times, once
per iteration style, folding every code into a rolling total and counting
vowels on each pass. Every entry uses hand-written loops only: no built-in
iteration mechanism over the array (no for-of/range-over-data, iterator
adapters, or generators) is the mechanism in any entry, generation included.

## Workload

Constants shared by every entry:

```text
LEN  = 1000000
MOD  = 65521
seed = 97531
```

Generation: an xorshift64 stream (`x ^= x << 13; x ^= x >> 7; x ^= x << 17`
on a 64-bit state) seeded with `97531` produces, per element,
`code = 97 + (next % 26)` (`'a'`..`'z'`). The codes are stored in an `i64`
array in generation order.

Then three passes run in order, each starting with `vowels = 0` and folding
every code into the running `total` (starting at `0`):

```text
total = (total * 31 + code) % MOD
```

and counting vowels (`code` in `{97, 101, 105, 111, 117}`, checked by
explicit equality in every entry). At the end of each pass the vowel count
is folded in once:

```text
total = (total * 31 + vowels) % MOD
```

The three passes are:

1. **Index loop**: `for i = 0..LEN-1`, reading `codes[i]`.
2. **Iterator object**: `CharIter { arr, index }` with hand-written
   `hasNext()` (`index` is below the array length) and `next()` (returns
   `arr[index]`, then increments `index`), consumed by an explicit
   `while (hasNext())` loop.
3. **Reverse index loop**: `for i = LEN-1 down to 0`.

Each pass counts 192553 vowels. Stdlib basics only; no external packages.

Expected stdout (2 lines):

```text
1000000
40484
```

Run: `python benchmarks/custom/runner/run_benchmark.py --only char-iteration`

## Deviations

The workload, constants, generation, `CharIter` fields, `next`/`hasNext`
logic, loop order, folds and output are identical in every entry. Only
spellings forced by each language differ:

- **Rust** spells the predicate `has_next` (snake_case), stores `arr` as a
  slice reference, and does not implement the `Iterator` trait; the reverse
  pass is a hand-written `while` loop, not a `.rev()` adapter. Its build
  uses the GNU target (`rustc --target x86_64-pc-windows-gnu`) on Windows.
- **Go** uses pointer-receiver methods and `for hasNext()` loops.
- **Goose** has no classes or methods, so the iterator state lives in a
  plain struct and the protocol is free functions (`char_has_next`,
  `char_next`) taking a reference (`CharIter&`) to the state. Goose also
  requires a resizable field to be a struct's final field, so its
  `CharIter` declares `arr` last (as a reference slice, `i64[>..]&`, bound
  by reference with no copy); `LEN`/`MOD` appear as literals (`1000000`,
  `65521`, `999999`) in the Goose entry, as in the other Goose entries.
- **JavaScript** uses `BigInt` only inside the xorshift64 generation
  (64-bit shifts); codes, counters and the fold are plain numbers, exact
  well below 2^53.
- **Java** keeps the xorshift state in a signed `long` bit pattern, using
  `>>>` and `Long.remainderUnsigned(r, 26)` for the generation step.
- **C++** stores `CharIter.arr` as a pointer to the generated vector
  (`hasNext()` reads `arr->size()`); **Rust** stores it as a slice
  reference. Both refer to the generated array without copying. Unlike
  `iterators-generators`, `CharIter` here has only `arr` and `index`, so
  `hasNext()` compares `index` against the array length on each call
  instead of a stored `limit` field.
- **Python** writes every loop as an explicit `while` on an index or on
  `hasNext()`, with no `range`/`for`-in over the data.
- **cp3** converts the unsigned generation remainder and the array
  `.length` with `parseTo<i64>(...)` where the native `i64` values are
  needed; the loops, fields and folds are otherwise the same.
