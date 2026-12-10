---
title: "prompt-context-builder"
description: "Simulated chat prompt assembly, identical in every language."
---
Simulated chat prompt assembly, identical in every language.

## Workload

- `SYSTEM_LEN = 8192`: the system string is generated character by
  character, character `i` (0-based) is `chr(32 + ((i * 31) % 95))`
  (printable ASCII 32..126).
- `WINDOW = 400`: the context window holds at most 400 message strings.
  When a push would exceed 400, the oldest message is evicted (shifted
  out of the front).
- `STEPS = 30000`: step `s` (0-based) composes one message of about 700
  characters:
  - a `SYSTEM` slice of length 512 starting at
    `(s * 7919) % (8192 - 512)`,
  - the separator `"|"`,
  - a tool chunk of length `128 + (s % 128)`, where tool character `j`
    is `chr(32 + (((s * 131 + j * 17) % 95)))`.

  The message is pushed onto the window and the oldest is evicted when
  the window exceeds `WINDOW`.
- Every 25 steps (`s % 25 == 24`, 1200 serializations in total) the
  whole context is serialized with the hand-written serializer below
  and folded into the total (see Fold).

Constants are unchanged from the design (`STEPS = 30000`,
`WINDOW = 400`): the slowest entry's standalone run is a few seconds,
well under the ~20 s adjustment threshold, so no rescaling was needed.

## Serializer (hand-written, identical everywhere)

No library JSON serializer is used anywhere. The text is exactly

```
{"system":"<SYSTEM>","messages":["<m0>","<m1>",...]}
```

with no spaces. The escape rule is only:

- backslash `\` -> `\\` (applied first),
- quote `"` -> `\"`.

(All generated characters are >= 32, so there are no control
characters to escape.) The serializer builds a parts array -- the
literal prefix `{"system":"`, the escaped system, the literal
`","messages":[`, then per message an optional `,` separator, `"`, the
escaped message and `"`, and finally `]}` -- and joins the parts with
an empty separator. Text is never built by `+=` in a loop in any entry.

Because the serialized text starts with `{` and ends with `}`, the
fold below depends only on each serialization's length, but every
entry really builds the full text (about 280 KB once the window is
full) on every serialization.

## Fold and output

Per serialization:

```
total = (total + len(text) * 31 + code(text[0]) + code(text[len-1])) % 1000000007
```

where `code` is the byte/codepoint value (`text[0]` is `{` = 123 and
the last character is `}` = 125). The program prints one line: the
final `total`.

Constants: `SYSTEM_LEN = 8192`, `WINDOW = 400`, `STEPS = 30000`,
`MOD = 1000000007`.

## Expected output

`992524290`

Derived independently of every entry by length-only arithmetic: the
escaped system length is 8365 (173 of its 8192 characters are `\` or
`"`), each message's escaped length follows from the same two formulas
above, the window is replayed as a queue, and each text length is
`11 + 8365 + 14 + sum(2 + escaped_len(m)) + (count - 1) + 2` folded as
above. The independent computation and all entries agree.

## Per-language spellings (unavoidable differences only)

- Escape is the same two-step rule everywhere. Entries whose language
  has a replace-all spelling write it as two sequential replacements
  (backslash first): Python `str.replace`, JS `replaceAll`, Rust
  `str::replace`, Go `strings.ReplaceAll`, Java `String.replace`, cp3
  `replaceAll`.
- C++ `std::string` has no replace-all, so its `escapeText` writes the
  same rule out per character into a `std::string` buffer, and its
  parts-join is a manual loop over the parts vector (there is no
  standard join).
- Goose spells text as `u8` buffers (as in the other goose string
  entries), so its serializer appends literals and escaped runs
  directly to one growable byte buffer instead of a parts array plus
  join; the escape is the same two-case rule written out over the
  buffer (runs between specials are appended as one slice, the
  spelling of goose's own JSON writer). Goose also rejects resizable
  values as array elements (`error: array elements may not be
  resizable: Msg`), so its window is one preallocated flat pool of 400
  fixed 768-byte slots (the longest message is 512 + 1 + 255) plus a
  length per slot, read back in logical order through a head/count
  ring. The window contents and eviction order are identical.
- Window eviction is front-removal in each language's array spelling:
  `pop(0)` (Python), `shift()` (JS, cp3), `Vec::remove(0)` (Rust),
  reslicing `window[1:]` (Go), `ArrayList.remove(0)` (Java),
  `erase(begin())` (C++), ring head advance (Goose).
- cp3 `String.slice` takes `number` indices, so the slice bounds go
  through `parseTo<f64>` (the native-mode spelling used by the other
  cp3 string entries). cp3 strings are immutable: every concatenation
  and join copies, and that copying is part of what the cp3 row
  measures.
- Rust was built with `--target x86_64-pc-windows-gnu` on this machine
  (no MSVC `link.exe`); that is the runner's own target selection.

## Omits

None. All eight languages (cpp, rust, go, js, python, java, cp3,
goose) have entries and reproduce the expected output.

## Run

`python benchmarks/runner/run_benchmark.py --only prompt-context-builder`

## Results

_Updated 2026-12-10T09:18:47 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * prompt-context-builder  expected = 992524290 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       428.5    428.5   428.5    -  1.99x faster      4.9       58
  cp3         854.8    854.8   854.8    -      baseline     11.2      554
  cpp        1018.8   1018.8  1018.8    -  1.19x slower      6.1       29
  java       1168.2   1168.2  1168.2    -  1.37x slower    660.8        3
  go         1198.7   1198.7  1198.7    -  1.40x slower     20.9     1770
  js         1223.6   1223.6  1223.6    -  1.43x slower    122.9        -
  python     1479.5   1479.5  1479.5    -  1.73x slower     14.0        -
  rust       1907.5   1907.5  1907.5    -  2.23x slower      6.8      846
    +  output verified: 8/8 match oracle '992524290'
```
