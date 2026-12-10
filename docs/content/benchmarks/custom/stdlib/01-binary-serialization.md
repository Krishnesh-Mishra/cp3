---
title: "binary-serialization"
description: "Stdlib-only binary serialization workload, identical in all eight entries. Generate 80,000 records, encode them into one exact-size little-endian buffer (size computed in a..."
---
Stdlib-only binary serialization workload, identical in all eight entries.
Generate 80,000 records, encode them into one exact-size little-endian
buffer (size computed in a first pass, allocated once, no growing buffer in
the encode loop), then decode sequentially verifying every field against
the retained originals (floats compared by raw f64 bits), and fold three
checksums over the decoded stream.

## Record generation (identical everywhere)

For `i` in `0 .. 79999`:

- `id = i` (i32)
- `score = ((i * 37) % 100000) / 1000.0` (f64)
- `name = "rec-" + i` (ASCII, 5..9 bytes)
- `tagCount = i % 5` (0..4), `tags = ["t0", "t1", ...]` (each 2 bytes)
- `opt` present iff `i % 3 == 0`; then `optScore = ((i * 53) % 10000) / 1000.0` (f64)

Originals are kept in an array during generation (tuples in Python, objects
in JS, structs in Go/Rust/C++/Java/Goose, a `Rec` class array in cp3).
Goose stores the name bytes per record in a `u8[..16]` (goose array
elements may not be resizable; the longest name is 9 bytes) and
regenerates the fixed two-byte tags from `tagCount` at encode/verify time,
which is the same deterministic original.

## Binary format (little-endian, exact byte layout)

```
u32le  recordCount
per record:
  u8     flags            bit0 = hasOpt, bits1-3 = tagCount
  i32le  id
  f64le  score
  u16le  nameLen, then nameLen name bytes
  per tag: u16le len, then len tag bytes
  if hasOpt: f64le optScore
```

No padding, no other fields.

## Encode: two-pass exact-size allocation per language

Pass 1 computes the total size from the retained originals; the encode
buffer is allocated at exactly that size once and filled at offsets:

| language | exact allocation | writers |
| --- | --- | --- |
| python | `bytearray(size)` | `struct.pack_into` (`<I`/`<i`/`<d`/`<H`), index assign for flags, slice assign for name/tag bytes |
| js | `new Uint8Array(size)` | `DataView(buf.buffer, buf.byteOffset, buf.byteLength)` LE setters, `buf.set(bytes, pos)` |
| go | `make([]byte, size)` | `binary.LittleEndian.PutUint32/16/64`, `copy` |
| java | `new byte[size]` | `ByteBuffer.wrap(buf).order(LITTLE_ENDIAN)` sequential puts |
| rust | `vec![0; size]` | `to_le_bytes` copies at offsets (`copy_from_slice`) |
| cpp | `std::vector<uint8_t>(size)` | LE shift writers; f64/i32 bit patterns via `memcpy` into integer bits, name/tag bytes via `memcpy` |
| cp3 | `new Uint8Array(size)` | `DataView` over `bytes.buffer`, LE setters - see the cp3 note below |
| goose | `u8[>..]` sized once with `resize(total, 0)` | manual LE shift writers at offsets - see the goose note below |

## Decode and folds (identical everywhere)

Sequential reads; every field (count, flags, id, score bits, name length
and bytes, tag lengths and bytes, opt bits when present, final offset) is
checked against the generated original. Score/opt are compared by raw
f64 bits (`Float64bits`/`to_bits`/`doubleToRawLongBits`/struct bits/
DataView lo-hi words/`bytes_of` bits), not by float equality. A mismatch
is a hard failure (exception/panic/abort/assert, exit non-zero).

Folds over the decoded stream, in record order:

- `L` = encoded length.
- `idSum` = `sum(id) % 1000000007`.
- `bitsFold`: for `score`, and for `opt` when present, reinterpret the f64
  bits as u64, split into lo/hi u32, then
  `h = (h * 31 + lo % 1000003 + hi % 1000003) % 1000000007`.
- `nameHash`: rolling over all name and tag bytes in order,
  `h2 = (h2 * 31 + byte) % 1000003`.

Four output lines, identical in every language:

```
2762230
199959979
555859615
305707
```

### Expected-value derivation

`L` by formula: header 4 + per-record base `1+4+8+2+len("rec-"+i)` summed
over all records (1,908,890) + tag fields `sum(2+2)` over all tags
(160,000 tags, 640,000) + opt fields `8 * 26,667` (213,336) = **2,762,230**.

The three folds were derived independently by a Python oracle recomputing
them directly from the generation formulas (no encoding involved:
`idSum` is the plain sum of `0..79999 mod 1000000007`; `bitsFold` folds
`struct`-packed bits of the formula scores; `nameHash` rolls the formula
name/tag bytes). Every language entry reproduces all four lines exactly,
which cross-checks the folds mechanically across implementations.

## cp3 notes (shipped binary governs)

The suite builds cp3 entries with the shipped compiler,
`build/windows-release/bin/cp3c.exe` (cp3c 0.3.1). On that binary the
Node-style `Buffer` numeric methods are absent:
`Buffer.writeUInt32LE`/`readFloatLE` etc. fail with CP3305 (there is also
no byte-index write on `Buffer` in native mode - see
`dsa-array/buffer-copy`). The entry therefore uses the probe-verified
fallback, exactly as in `dsa-array/typed-array-sum` and
`memory/zero-copy-buffer-slice`:

- storage is `new Uint8Array(size)` (sized with `parseTo<usize>(total)`);
- all scalar writes/reads go through `new DataView(bytes.buffer)` with
  `setUint32/setInt32/setFloat64/setUint16/setUint8` and the matching
  getters, `littleEndian = true`;
- DataView setter *value* arguments take `number` on the shipped binary,
  so integer values are spelled `parseTo<f64>(...)` (probe-verified:
  passing `u32/i32/u16/u8` values is CP3411);
- offsets are `isize`; getter results convert with `parseTo<i64>(...)`;
- name/tag bytes move through `charCodeAt` (ASCII, so code == byte);
- f64 raw bits for verification and the fold come from a scratch 8-byte
  `DataView` (`getUint32` lo/hi) and from the encoded bytes themselves.

A one-record probe exercising every setter/getter above was built and run
on the shipped binary during authoring before the real entry was written;
the probe file itself is not shipped (it lived in this folder's scratch
area and was removed after verification).

## Goose notes

The vendored `benchmarks/runner/goose/stdlib/binary.goose` provides only
checked *readers* for u16le/u32le/bytes (no i32/f64 reads, no writers), so
the goose entry mirrors its shift pattern for reads and writes i32/f64
fields with the same manual LE shifts. Two goose specifics:

- `as!` from f64 to u64 is a numeric conversion in goose, not a bit
  reinterpret (1.5 becomes 1), so raw f64 bits use the `bytes_of(f64[1])`
  pattern from the vendored `json.goose` `bits_of`.
- The encode buffer is a `u8[>..]` pre-sized once with `resize(total, 0)`
  (growing a goose `resize` requires the fill value) and filled by index;
  records store names in `u8[..16]` because goose forbids resizable array
  elements in a struct stored in an array.

## Omissions

None. All eight compute languages are present (cpp, rust, go, js, python,
java, cp3, goose), stdlib only in each (struct/DataView/ByteBuffer/
encoding-binary/`to_le_bytes`/memcpy - no serde/protobuf/codec libraries).

RECORDS stays at 80,000: no entry approached the ~20 s/run adjustment
threshold in the workload itself (see timings below).

## Standalone verification (authoring pass)

Each entry was built and run once standalone on this machine (cp3 with
the shipped `build/windows-release/bin/cp3c.exe build src/index.cp3` from
the cp3 folder; rust with `--target x86_64-pc-windows-gnu`, the target
the runner itself selects on this box because no MSVC `link.exe` is
present; goose with the vendored `benchmarks/runner/goose/goose.exe`).
Every entry printed exactly the four expected lines and exited 0.
Single-run walls were informational only (the machine had other
user/suite processes running): python ~3.0 s, js ~0.8 s, go (`go run`)
~2.9 s, cpp build+run ~3.1 s, rust build+run ~1.3 s, java build+run
~1.7 s, goose build ~1.1 s + run ~0.5 s, cp3 first build+run ~25 s under
concurrent load (run-only rerun ~0.13 s). The cp3 first-pass wall is a
build-under-load artifact, not workload cost; no language's run exceeded
~3 s.

## Run one by hand

From each language's folder (cp3 from its folder, with the shipped binary):

```bash
# cpp
g++ -std=c++20 -O2 -o binary-serialization.exe main.cpp
./binary-serialization.exe

# rust
rustc -O main.rs -o binary-serialization.exe
./binary-serialization.exe

# go
go build -o binary-serialization.exe main.go
./binary-serialization.exe

# js
node main.mjs

# python
python main.py

# java
javac -d out Main.java && java -cp out Main

# goose
goose build -o binary-serialization.exe main.goose
./binary-serialization.exe

# cp3 (from this folder's cp3/ subdirectory, shipped binary)
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

The suite runs this case through `runner.py` (`compute_case_main` in
`benchmarks/runner/benchlib.py`) with `relpath` `stdlib/binary-serialization`;
the expected output above is the `expected` string there.

## Results

_Updated 2026-12-10T09:22:49 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * binary-serialization  expected = 2762230
199959979
555859615
305707 | cross-language checksum | median/best/p95 ms; CV = va..
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         105.0    105.0   105.0    -  7.09x faster     20.8       27
  rust        193.4    193.4   193.4    -  3.85x faster     22.3      846
  go          271.6    271.6   271.6    -  2.74x faster     24.6     1768
  goose       316.1    316.1   316.1    -  2.35x faster     11.3       60
  js          534.7    534.7   534.7    -  1.39x faster    258.1        -
  python      611.7    611.7   611.7    -  1.22x faster     45.5        -
  java        730.2    730.2   730.2    -  1.02x faster     74.9        4
  cp3         744.2    744.2   744.2    -      baseline     30.0      586
    +  output verified: 8/8 match oracle '2762230\n199959979\n555859615\n305707'

gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 7.09x cpp (105 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 3.85x rust (193 ms), tripwire 1.20x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 2.74x go (272 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.39x js (535 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.22x python (612 ms), tripwire 1.00x
gate: BIG WARN (fix this): binary-serialization: cp3 744 ms is 1.02x java (730 ms), tripwire 1.00x
```
