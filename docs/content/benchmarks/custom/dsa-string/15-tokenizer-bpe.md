---
title: "tokenizer-bpe"
description: "Append words from a fixed 64-word vocabulary to a text of at least TEXTBYTES = 300000 bytes, encode the text with 64 fixed merge ranks (one left-to-right pass per rank), fold..."
---
Append words from a fixed 64-word vocabulary to a text of at least
`TEXT_BYTES = 300000` bytes, encode the text with 64 fixed merge ranks
(one left-to-right pass per rank), fold the resulting token ids, decode
the ids back by iterative expansion, and check the decoded bytes against
the original text. Output is four lines: token count, fold, total merges
performed, and decoded-match flag (`1`):

```
233339
6459
66666
1
```

## Vocabulary (identical in every entry)

Exactly 64 lowercase words, listed explicitly in each entry:

`time, year, work, home, over, under, river, stone, forest, mountain,
garden, silver, golden, winter, summer, spring, autumn, morning, evening,
window, village, planet, harbor, meadow, breeze, cloud, storm, thunder,
lightning, rainbow, sunshine, moonlight, starlight, firefly, butterfly,
dragonfly, ladybug, grasshopper, caterpillar, honeybee, dragon, phoenix,
unicorn, griffin, wizard, knight, warrior, healer, archer, rogue, bard,
monk, priest, temple, castle, tower, bridge, tunnel, canyon, valley,
desert, oasis, island, lagoon`

(The goose entry stores the same words as a flat `i64` code array with
code `0` between words; each line of the push sequence is commented with
the word it spells. Goose string precedents use code arrays throughout.)

## Generation (identical in every entry)

All arithmetic is a 32-bit LCG, `next = (state * 1664525 + 1013904223)`
masked/wrapped to 32 bits.

- Text: state starts at `4242`. Repeatedly append
  `WORDS[next() % 64]` plus a space byte (`32`) until the byte length is
  at least `TEXT_BYTES` (final generated length 300005 bytes; the last
  word may overshoot).
- Merge table: state restarts at `777`. For each rank `r` (0..63, token
  id `256 + r`): draw a word index `wi = next() % 64`, draw a position
  `pos = next() % (len(word) - 1)`, and take the pair
  `(a_r, b_r) = (byte(word[pos]), byte(word[pos+1]))` - two adjacent
  bytes actually present in a vocabulary word. No training and no
  tokenizer library anywhere; the table is fixed before encoding starts.

Why not the naive draw `a = next() % (256 + r)`, `b = next() % (256 + r)`
from the original workload sketch? Probed with these words and seeds, it
merges nothing at all: 0 of 256 ranks ever merge at 60000 bytes (and 0 of
64 at the final size), because almost every drawn component is a byte
value that never occurs in the text (digits, uppercase, control codes,
or a token id no rank created). Biasing only to the byte values present
(space + lowercase) still leaves most ranks unmatched (about 18% of
ranks merge at 256 ranks). The word-bigram draw above is the common
adjustment: components are bytes present in the text and adjacent in a
word, so the table actually engages.

## Encode, fold, decode

Token ids start as the text bytes (all ASCII, so byte == code). For each
rank `r` in order, one left-to-right pass merges every non-overlapping
occurrence of `(a_r, b_r)` into id `256 + r`, counting merges. No pair
hash map is needed: each pass compares against the rank's scalar pair.

- Fold: `h = (h * 31 + id) % 1000003` over the final token ids.
- Decode: each final id is expanded back to bytes with an explicit
  stack (push the id; pop; bytes are emitted, ids >= 256 push their pair
  back in reverse order). Both the original and decoded byte sequences
  are folded with the same fold and compared byte by byte.
- Output: token count, encoded fold, total merges, decoded-match flag.

Merge hits at the final constants: **37 of 64 ranks merge at least once
(57.8%)**, 66666 merges in total (300005 bytes -> 233339 tokens).

## Scale

The workload sketch started at 300000 bytes x 512 ranks. A literal
Python run of the scalar-pass encode at 300000 x 512 took ~56 s in
probing, over the ~20 s allowance, so `MERGES` was reduced to 64 in all
languages while keeping `TEXT_BYTES = 300000` (the reduction is common to
every entry; the algorithm is unchanged). At 300000 x 64 the slowest
entry (Python) runs in a few seconds standalone.

## Language notes

- C++ `uint32_t` arithmetic wraps by definition; Rust uses
  `wrapping_mul`/`wrapping_add`; Go `uint32` wraps; Java keeps the state
  in a masked `long`; JS uses `Math.imul(...) >>> 0`; Python and goose
  mask with `& 0xFFFFFFFF`; cp3 computes in `i64` and reduces
  `% 4294967296` (the product fits comfortably in `i64`).
- cp3 reads word bytes with `charCodeAt` (raw byte for this ASCII text)
  into `i64[]` token arrays; no `Map` is needed for the scalar-pair
  passes.
- Goose holds words, text, tokens and the decode stack as push-built
  `i64` arrays (see the vocabulary note above).

## Omits

None. All eight languages (cpp, rust, go, js, python, java, cp3, goose)
build and print the expected output.

Run: `python benchmarks/runner/run_benchmark.py --only tokenizer-bpe`

## Results

_Updated 2026-12-10T09:19:48 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * tokenizer-bpe  expected = 233339
6459
66666
1 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%         vs cp3  RSS MiB  bin KiB
  ------------------------------------------------------------------------
  cpp         112.5    112.5   112.5    -   3.85x faster      8.1       25
  rust        202.6    202.6   202.6    -   2.14x faster     11.5      844
  go          299.8    299.8   299.8    -   1.45x faster     27.9     1756
  cp3         433.2    433.2   433.2    -       baseline     22.1      564
  goose       434.1    434.1   434.1    -   1.00x slower     15.2       64
  js          531.2    531.2   531.2    -   1.23x slower    160.6        -
  java        728.1    728.1   728.1    -   1.68x slower     67.3        3
  python     9161.2   9161.2  9161.2    -  21.15x slower     25.3        -
    +  output verified: 8/8 match oracle '233339\n6459\n66666\n1'

gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 3.85x cpp (112 ms), tripwire 1.20x
gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 2.14x rust (203 ms), tripwire 1.20x
gate: BIG WARN (fix this): tokenizer-bpe: cp3 433 ms is 1.45x go (300 ms), tripwire 1.00x
```
