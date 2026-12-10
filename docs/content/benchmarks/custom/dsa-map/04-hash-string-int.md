---
title: "hash-string-int"
description: "One open-addressing hash table is exercised twice: first with integer keys, then reset and exercised with string keys. Every entry hand-writes the same table over parallel..."
---
One open-addressing hash table is exercised twice: first with integer keys,
then reset and exercised with string keys. Every entry hand-writes the same
table over parallel arrays; no entry uses a standard-library hash map
(`HashMap`/`HashSet`/`BTreeMap`/`dict`/`Map`/builtin `map`/`dictionary`) for
the table. The only containers are basic arrays and strings.

## Table rules (identical in every entry)

```text
CAP   = 524288 slots (a power of two)
empty = used[idx] == 0
probe = linear, step 1: idx = (idx + 1) & (CAP - 1)
```

There are no deletions and no resizing; the load factor stays below 0.5
(181169 distinct integer keys and 100000 distinct string keys in 524288
slots). Parallel arrays, indexed by slot:

```text
used[]     u8, 0 = empty, 1 = occupied
keyInt[]   the integer key (integer phase)
keyHash[]  u64 full hash of the stored key
val[]      the stored value
strArr[]   the string key (string phase; Goose stores codes, see below)
```

`put` starts at `hash & (CAP - 1)` and steps while the slot is used and the
stored key differs. Key equality is a full comparison, pre-filtered by the
stored hash: `keyHash[idx] == hash && key == storedKey`. An equal key
overwrites `val[idx]` and does not count as new; `put` returns 1 only for a
new slot, and the caller adds that to the distinct count. `get` probes the
same way and returns `-1` when it reaches an empty slot. Between the phases
only `used[]` is reset to 0 (the other arrays are gated by `used`, so their
stale contents cannot be read). String equality is whole-string equality,
equivalent to all 8 codes matching.

```text
idx = hash & (CAP - 1)
while used[idx] != 0 and key not equal at idx:
    idx = (idx + 1) & (CAP - 1)
```

## Hash functions

Integer keys, splitmix64-style finalizer on the key as `u64`, all arithmetic
wrapping modulo 2^64:

```text
z    = key + 0x9E3779B97F4A7C15
z    = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
z    = (z ^ (z >> 27)) * 0x94D049BB133111EB
hash = z ^ (z >> 31)
```

String keys, FNV-1a 64 over the character codes `0..25` (the stored code,
i.e. `char - 'a'` -- not the UTF-8 byte `97..122`):

```text
h = 14695981039346656037        (0xcbf29ce484222325)
for each code c in the string:
    h = (h ^ c) * 1099511628211 (0x100000001b3), wrapping u64
```

## Workload

Random stream: xorshift64 seeded with `12345`
(`y ^= y << 13; y ^= y >> 7; y ^= y << 17`). The stream is regenerated from
seed `12345` at the start of each of the four passes below, so the lookup
passes replay exactly the keys that were put.

Phase 1, integer keys (200000 puts, then 200000 lookups):

```text
key   = next % 1000000
value = key * 3 + 1
```

Phase 2, string keys (100000 puts, then 100000 lookups), fresh table:

```text
8 codes, each code = next % 26
string = the 8 characters 'a' + code
value  = firstCode * 100 + lastCode
```

Folds, in this order, `MOD = 65521`, `total` starting at 0:

```text
each lookup:        total = (total * 31 + (foundValue % MOD)) % MOD   (0 if absent)
after phase 1:      total = (total * 31 + distinctInt) % MOD
each phase-2 lookup: total = (total * 31 + (foundValue % MOD)) % MOD   (0 if absent)
after phase 2:      total = (total * 31 + distinctString) % MOD
```

Output is exactly 2 lines: `distinctInt`, then `total`.
(`distinctString` is 100000; it is folded but not printed.)

Expected stdout:

```text
181169
34992
```

Run: `python benchmarks/runner/run_benchmark.py --only hash-string-int`

## Language notes / deviations

Only the spelling of wrapping `u64` arithmetic differs; algorithm, hash
functions, probing, generation, phases and folds are identical.

- cpp: `uint64_t` arithmetic wraps by definition. Parallel arrays are
  file-scope static arrays.
- rust: the parallel arrays live in a `Table` struct (Rust has no mutable
  globals here); `wrapping_add`/`wrapping_mul` spell the wrap.
- go: `uint64` arithmetic wraps; tables are package-level arrays.
- java: `long` overflow wraps identically and `>>>` is the logical shift;
  stream values are read with `Long.remainderUnsigned` so `% 1000000` /
  `% 26` are unsigned remainders of the `u64` stream.
- js: `u64` values are `BigInt`; every multiply (and every left shift in
  `xs_next`) is masked with `& ((1n << 64n) - 1n)`. `keyHash` is a
  `BigUint64Array`; the slot index is `Number(hash & 524287n)`.
- python: plain `int` lists; every hash/stream operation that can overflow
  is masked to 64 bits. Runs in a few seconds.
- cp3: `typeSystem: "native"` for exact `u64`; `.wrappingAdd` /
  `.wrappingMul` spell the wrapping arithmetic because checked `+`/`*`
  trap on overflow. Big `u64` constants are written in decimal.
- goose: plain `u64` arithmetic wraps in a normal build. Goose strings are
  byte slices into a longer-lived buffer (a slice of a short-lived buffer
  does not outlive its destination), so instead of a `strArr` of strings
  this entry stores each key's 8 codes (`0..25`) in a flat `codeArr`
  parallel array -- slot `i` occupies `codeArr[i*8 .. i*8+8]` -- which is
  exactly the code sequence the other entries hash and compare; a small
  `codes_equal` helper does the 8-code comparison. Its `hash_string`
  therefore takes the `u8[8]` codes directly rather than a string.

## Results

_Updated 2026-12-09T15:14:09 by `python benchmarks/runner/run_benchmark.py --only hash-string-int --reps 3`._

```text
  * hash-string-int  expected = 181169
34992 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  goose       46.54    42.45   226.8  100.0  5.70x faster     20.9       60
  cpp         56.39    54.28   210.7   83.7  4.71x faster     33.2       22
  go          67.03    58.54   727.2  135.0  3.96x faster     27.2     1754
  rust        85.88    78.87   381.6   94.9  3.09x faster     30.8      842
  java        147.7    137.7   159.4    7.3  1.80x faster     75.7        3
  cp3         265.4    105.3   267.9   43.8      baseline     47.0      554
  js          594.3    590.8   615.5    2.2  2.24x slower     63.1        -
  python     1814.7   1811.6  1837.9    0.8  6.84x slower     61.4        -
    +  output verified: 8/8 match oracle '181169\n34992'

gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 4.71x cpp (56 ms), tripwire 1.20x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 3.09x rust (86 ms), tripwire 1.20x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 3.96x go (67 ms), tripwire 1.00x
gate: BIG WARN (fix this): hash-string-int: cp3 265 ms is 1.80x java (148 ms), tripwire 1.00x
```
