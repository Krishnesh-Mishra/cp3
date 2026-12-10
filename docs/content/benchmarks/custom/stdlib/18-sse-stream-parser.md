---
title: "sse-stream-parser"
description: "Every entry builds the same SSE text in memory, feeds it to a streaming parser in small pseudo-random chunks, parses each event's JSON payload, folds the fields into one hash,..."
---
Every entry builds the same SSE text in memory, feeds it to a streaming
parser in small pseudo-random chunks, parses each event's JSON payload, folds
the fields into one hash, and prints the event count and the hash.

## Workload

`EVENTS = 300000`. Event `N` (0-indexed) is exactly these bytes:

```text
id: N\n
data: {"id":N,"v":"t{N%1000}","score":M}\n
\n
```

with `M = (N * 37) % 100000` (an integer; the payload is compact JSON with no
spaces, integer-only formatting). Example, event 0:

```text
id: 0
data: {"id":0,"v":"t0","score":0}

```

The whole text is `16811450` bytes (about 16 MiB), built identically in memory
by every entry before any parsing starts.

### Chunk feeding

The parser is fed the text in chunks whose sizes come from an LCG32:

```text
state = 12345
per chunk: state = (state * 1664525 + 1013904223) mod 2^32
           size  = 1 + (state % 113)          # 1..113 bytes
```

One LCG step is taken per chunk, identically in every entry; the final chunk
is truncated at the end of the text. Chunk boundaries therefore fall inside
lines, inside the `data:` prefix, inside JSON strings, and between the two
`\n` of an event separator, exactly as a network stream would.

### Parser algorithm (identical in every entry)

State: `buffer` (string/byte buffer), `start` (offset of the current
incomplete event in `buffer`), `h = 0`, `count = 0`.

1. Append the next chunk to `buffer`.
2. Repeatedly find `"\n\n"` in `buffer` starting at `start`:
   - the completed event is `buffer[start..idx]`;
   - take the text after the `data: ` line prefix as the payload;
   - parse the payload's `id` and `score` fields;
   - fold: `h = (h * 31 + id + score) % 1000003`, `count++`;
   - `start = idx + 2`.
3. Compaction, after each chunk: if `start > 65536`, drop the processed
   prefix (`buffer = buffer[start:]`, `start = 0`). This keeps the buffer
   bounded: without it, appending to an immutable string would recopy the
   whole processed prefix on every chunk.
4. At end of input, flush any remaining non-empty buffer as one last event.
   The last event ends with `\n\n`, so normally nothing remains.

### Expected output

Two lines, count first, then the fold:

```text
300000
150657
```

`count` is 300000 by construction. `h = 150657` is the fold above applied to
`id = N`, `score = (N * 37) % 100000` for `N = 0..299999`, derived
independently of every entry (a direct loop over the formulas).

## Language notes

- **go**: `encoding/json` into a struct `{ID, V, Score}`. The parser buffer
  is a `[]byte` — Go's mutable byte string, the analogue of Rust's `String`,
  C++'s `std::string` and Java's `StringBuilder` in the other entries; the
  find/compaction steps are the same algorithm on bytes. (An immutable
  `string` buffer with `buf += chunk` was measured at 22-55 s standalone:
  the 64 KiB compaction window still recopies the buffer on every one of
  the ~295k chunks. The `[]byte` form runs in ~1.6 s.)
- **js**: `JSON.parse(payload)`.
- **python**: `json.loads(payload)`; plain dicts, no `__slots__`.
- **cp3**: `JSON.parse<Ev>(payload)` with
  `interface Ev { id: i64; v: string; score: i64; }`, `typeSystem: "native"`
  in `package.json`. Two notes:
  - The text is built as an array of event strings joined once, not by
    repeated `+=` on a growing string (same construction trick as
    `json-parse-large`), because cp3 strings are immutable.
  - The LCG32 state is held in a `u64` masked with `& 4294967295` after
    each step (the product fits in `u64`); the sequence is exactly the
    uint32 one.
  - Deviation (compiler bug, worked around naturally): the two-argument
    `buf.indexOf("\n\n", start)` form is accepted by the checker but
    codegens a three-argument call to the two-argument runtime helper
    (`src/std/string/include/cp3/std/string.hpp:644` `indexOf(s, needle)`),
    failing the C++ compile with `too many arguments to function call,
    expected 2, have 3`. The entry therefore searches the unprocessed tail
    slice `buf[start..]` and offsets the result — the tail is only the
    current incomplete event, so the slice is tiny and the parse is
    otherwise identical.
- **java / rust / cpp**: no JSON in the standard library, so the payload
  fields are hand-extracted with the same scan in all three: find the
  `"id":` / `"score":` marker, then read the consecutive decimal digits
  (the payload format is integer-only, so this is unambiguous). No
  third-party JSON library is used; the functional result is identical to
  the stdlib-parser entries. This follows the `json-parse-large` Java
  precedent of hand-rolling the payload parse in dependency-free stdlib
  code.
- **goose**: strings are byte buffers (`u8[>..]`), so the buffer/append/
  find/slice steps are the byte-array forms of the same algorithm, and the
  payload fields are extracted with the same hand scan as java/rust/cpp
  (deviation: goose's stdlib does ship a JSON reader, but the byte-buffer
  scan keeps this entry on the identical algorithm and avoids a tree parse
  per event; the result is identical).

Buffer representations differ only where the language's mutable-buffer
idiom differs: Java `StringBuilder` (`delete(0, start)` for compaction),
Rust `String` (`push_str` / `drain(..start)`), C++ `std::string`
(`append` / `erase(0, start)`), Go `[]byte` (`append` / copy tail to
front), Goose `u8[>..]` (push / rebuild tail). JS, Python and cp3 use
immutable strings with the compaction rule above.

## Omits

None. All eight compute languages are present: cpp, rust, go, js, python,
java, cp3, goose.

EVENTS was not adjusted: the slowest standalone verification was about
2 s per run (cp3), well under the ~20 s/run adjustment threshold, and no
entry is noise-fast at this size.

## Run one by hand

From each language's folder:

```bash
# cpp
g++ -std=c++20 -O3 -o sse-stream-parser.exe main.cpp
./sse-stream-parser.exe

# rust (benchlib uses the gnu target on machines without link.exe)
rustc -C opt-level=3 -o sse-stream-parser.exe main.rs
./sse-stream-parser.exe

# go
go build -o sse-stream-parser.exe main.go
./sse-stream-parser.exe

# js
node main.mjs

# python
python main.py

# java
javac -d . Main.java
java Main

# goose (vendored compiler)
../../runner/goose/goose.exe build -o sse-stream-parser.exe main.goose
./sse-stream-parser.exe

# cp3 (from this case's cp3/ folder; compiler at the repo root)
build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

Rerun the row with `python benchmarks/runner/run_benchmark.py --only sse-stream-parser`.

## Results

_Updated 2026-12-10T09:17:23 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * sse-stream-parser  expected = 300000
150657 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  goose       193.2    193.2   193.2    -  4.67x faster     20.5       60
  rust        209.2    209.2   209.2    -  4.31x faster     20.8      844
  java        250.8    250.8   250.8    -  3.60x faster    109.3        2
  cpp         258.5    258.5   258.5    -  3.49x faster     20.8       29
  go          578.3    578.3   578.3    -  1.56x faster     49.3     2160
  cp3         901.7    901.7   901.7    -      baseline     78.3      876
  python     1040.7   1040.7  1040.7    -  1.15x slower     61.7        -
  js         1139.4   1139.4  1139.4    -  1.26x slower    292.1        -
    +  output verified: 8/8 match oracle '300000\n150657'

gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 3.49x cpp (259 ms), tripwire 1.20x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 4.31x rust (209 ms), tripwire 1.20x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 1.56x go (578 ms), tripwire 1.00x
gate: BIG WARN (fix this): sse-stream-parser: cp3 902 ms is 3.60x java (251 ms), tripwire 1.00x
```
