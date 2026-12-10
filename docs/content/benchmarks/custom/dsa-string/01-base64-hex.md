---
title: "base64-hex"
description: "Generate LEN = 300003 bytes from xorshift64 seeded with 11223 (y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17, 64-bit unsigned, advanced once per byte), taking byte = next %..."
---
Generate `LEN = 300003` bytes from xorshift64 seeded with `11223`
(`y = x; y ^= y << 13; y ^= y >> 7; y ^= y << 17`, 64-bit unsigned,
advanced once per byte), taking `byte = next % 256` for each state,
into an `i64` array `bytes[]`. `300003` is divisible by 3, so the main
array needs no base64 padding; padding is covered by the tail phase.

One running `total` starts at `0` and is carried through all four
phases in order; every fold is `total = (total * 31 + x) % 65521`, so
the total only matches if every phase runs in the same order.

Phase 1 - hex: for each byte, `hi = byte / 16` and `lo = byte % 16`
are the two hex digits (via the table `"0123456789abcdef"`, digit `d`
is `table[d]`). Fold each digit value itself (`hi`, then `lo`, each
`0..15`) - not its ASCII code.

Phase 2 - base64 encode: process triples `(b0, b1, b2)` with
`n = (b0 << 16) | (b1 << 8) | b2` and indices `(n >> 18) & 63`,
`(n >> 12) & 63`, `(n >> 6) & 63`, `n & 63`, mapped through the
alphabet `"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"`.
Fold each alphabet code (its ASCII value) in order - the only fold in
this phase, the index itself is not folded separately. The pad count
here is `0`, because `LEN % 3 == 0`.

Phase 3 - tail padding: separately encode the 1-byte array `[200]` and
the 2-byte array `[200, 201]`. Missing bytes are zero for the index
computation, and pad positions fold `'='` (61) instead of an alphabet
code, in order: `[200]` folds `121, 65, 61, 61` (`yA==`) and
`[200, 201]` folds `121, 77, 107, 61` (`yMk=`).

Phase 4 - base64 decode: regenerate the Phase 2 indices from the
bytes with the identical triple/index formulas, decode each triple
back to bytes (`d0 = (i0 << 2) | (i1 >> 4)`,
`d1 = ((i1 & 15) << 4) | (i2 >> 2)`, `d2 = ((i2 & 3) << 6) | i3`), and
fold each decoded byte. Correct decoding reproduces the original
bytes, so a decode bug diverges the total.

Rules: every encode/decode step is a hand loop in every entry; the
standard library is used only for plain arrays and IO. No library
base64/hex codec is used anywhere (no `Buffer` base64/hex, no Python
`base64` module, no Java `Base64` codec), and there are no external
packages.

Constants: `LEN = 300003`, `MOD = 65521`, seed `11223`.

Expected stdout (2 lines): `300003` then `29759`.
Run: `python benchmarks/runner/run_benchmark.py --only base64-hex`

## Run one by hand

From each language folder (from the repo root for cp3):

```bash
# cpp
g++ -std=c++20 -O3 -o base64-hex.exe main.cpp
./base64-hex.exe

# rust
rustc -C opt-level=3 -o base64-hex.exe main.rs
./base64-hex.exe

# go
go build -o base64-hex.exe main.go
./base64-hex.exe

# java
javac -d . Main.java
java Main

# js
node main.mjs

# python
python main.py

# goose
goose build -o base64-hex.exe main.goose
./base64-hex.exe

# cp3 (from repo root)
build/windows-release/bin/cp3c.exe run benchmarks/cases/dsa-string/base64-hex/cp3/src/index.cp3
```

(on a Windows host without MSVC `link.exe`, the runner passes
`--target x86_64-pc-windows-gnu` to `rustc`, as in
`benchmarks/runner/run_suite.py`.)

Deviations: only the plumbing needed to spell the same unsigned
64-bit stream and table lookups in each language differs. Java holds
the stream in a signed `long`, so it uses `>>>` for the `>> 7` step
and `Long.remainderUnsigned` for `% 256`; JavaScript keeps the stream
in masked `BigInt` (its bitwise operators are 32-bit; the triple
packing itself fits in 32 bits) and spells integer division by 16 as
`(b / 16) | 0`; Python masks its left shifts to 64 bits. Goose's
alphabet is a flat `i64[64]` array of ASCII codes in alphabet order. CP3 looks alphabet codes up with
`charCodeAt(parseTo<usize>(index))` converted by `parseTo<i64>(...)`,
and spells the Phase 3 literals with `parseTo<i64>(200)` /
`parseTo<i64>(201)`, because native mode has no implicit
`number` to `i64` conversion. Generation, index formulas, pad
handling, decode formulas and fold order are otherwise identical in
all eight entries.

## Results

_Updated 2026-12-09T15:36:46 by `python benchmarks/runner/run_benchmark.py --only reverse-complement,regex-redux,strings-ops,string-builder,parse-numbers,char-iteration,kmp-search,base64-hex,unicode-upper,template-format --reps 3`._

```text
  * base64-hex  expected = 300003
29759 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms    CV%        vs cp3  RSS MiB  bin KiB
  -------------------------------------------------------------------------
  go          21.13    19.97   539.1  154.8  7.96x faster      4.9     1752
  rust        23.00    21.61   200.9  126.0  7.31x faster      7.0      840
  cpp         26.59    20.61   136.4  106.5  6.33x faster      6.5       21
  goose       33.20    30.59   143.5   93.3  5.07x faster      6.7       59
  java        102.5    85.15   109.4   12.6  1.64x faster     41.6        2
  js          124.0    122.3   134.3    5.1  1.36x faster     45.3        -
  cp3         168.2    27.12   186.8   68.6      baseline     12.8      540
  python      326.7    309.0   361.8    8.1  1.94x slower     18.0        -
    +  output verified: 8/8 match oracle '300003\n29759'

gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 6.33x cpp (27 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 7.31x rust (23 ms), tripwire 1.20x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 7.96x go (21 ms), tripwire 1.00x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 1.36x js (124 ms), tripwire 1.00x
gate: BIG WARN (fix this): base64-hex: cp3 168 ms is 1.64x java (102 ms), tripwire 1.00x
```
