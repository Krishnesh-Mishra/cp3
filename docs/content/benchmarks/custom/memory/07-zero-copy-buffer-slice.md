---
title: "zero-copy-buffer-slice"
description: "Contrast with dsa-array/buffer-copy: that case builds a fresh owning 64 KiB buffer on every iteration (allocation + copy + reassembly). This case builds one buffer, then..."
---
Contrast with `dsa-array/buffer-copy`: that case builds a fresh *owning*
64 KiB buffer on every iteration (allocation + copy + reassembly). This case
builds one buffer, then creates 5,000,000 *views* of length 128 into it and
reads three bytes from each. Nothing is copied (except cp3, see the binary-lag
note below).

## Workload (identical in all eight entries)

- `BIG = 8388608` (8 MiB), filled with `byte[i] = 32 + ((i * 31) % 95)`
  (printable ASCII, 32..126, so a byte value equals its character code
  everywhere).
- `VIEWS = 5000000` views of length 128 at LCG offsets, `VIEW_LEN = 128`.
  The LCG state starts at `123456789` and advances once per view, before the
  offset is taken:
  `state = (state * 1664525 + 1013904223) % 4294967296` (mod 2^32; languages
  with wrapping `uint32` get the same sequence for free), then
  `offset = state % (BIG - VIEW_LEN + 1)`, i.e. `offset` ranges over
  `[0, BIG - 128]`, so the view never runs past the end.
- Per view: read the view length `n`, then fold the first, middle
  (`n / 2` = index 64) and last (`n - 1` = index 127) bytes:
  `total = (total + first + middle + last) % 1000000007`.

## Expected output

Two lines (view count, then fold total), identical in every language:

```
5000000
184935811
```

`184935811` is that fold over the LCG offsets above; the python snippet in
the case history that produced it recomputes the fold directly from the
pattern formula without any buffer at all.

## View mechanism per language

| language | buffer | view (zero-copy mechanism) |
| --- | --- | --- |
| cpp | `std::vector<std::uint8_t>` | `std::string_view` over `buf.data() + offset`, length 128: a non-owning pointer+size pair into the vector storage |
| rust | `Vec<u8>` | `&buf[offset..offset + 128]`: a fat-pointer slice reference into the Vec allocation |
| go | `[]byte` | `buf[offset : offset+128]`: a slice header sharing the backing array |
| js | Node `Buffer` | `buf.subarray(offset, offset + 128)`: shares the parent buffer's memory |
| python | `bytearray` behind a `memoryview` | `memoryview[offset : offset + 128]`: memoryview slices share the underlying buffer (slicing `bytes`/`bytearray` would copy, so the entry slices the memoryview) |
| java | `byte[]` wrapped in a `ByteBuffer` | `parent.slice(offset, 128)`: the child buffer shares the parent's backing array at the offset |
| goose | `u8[>..]` | `buf[offset..offset + 128]`: a range slice into the parent array (the syntax the vendored stdlib binary reader uses), typed as a slice view |
| cp3 | `std/data` `Buffer` | `buf.slice(parseTo<isize>(offset), parseTo<isize>(offset + 128))`, then `slice.toString()` and `charCodeAt` for the three bytes - see the binary-lag note: on the shipped binary this is the closest available spelling and it is **not** a true zero-copy view |

## cp3 binary lag (shipped binary governs)

The suite builds cp3 entries with the shipped compiler,
`build/windows-release/bin/cp3c.exe` (cp3c 0.3.1), which lags the source tree
for buffer APIs. The cp3 entry therefore uses only APIs proven on that
binary. Probes run against the shipped binary during authoring (the real
entry builds and runs; the three rejected spellings fail exactly as shown):

- `Buffer.slice(offset, end)` with `parseTo<isize>` offsets **runs** - this is
  the spelling the entry uses, with byte values read back through
  `slice.toString()` + `charCodeAt` (ASCII-safe pattern, so code == byte).
- `buf.subarray(...)` is **absent** on the shipped binary:
  `error: CP3305: Buffer has no method 'subarray'`.
- `buf.fill(...)` is **absent**: `error: CP3305: Buffer has no method 'fill'`.
- Byte index-write `buf[i] = v` is **absent**:
  `error: CP3204: invalid assignment target: this target has no C++ write form`.

Two consequences, stated plainly:

1. **cp3's row is a slice+convert path, not a zero-copy view.** On the landed
   surface `Buffer` has value semantics and `slice` copies (the
   `dsa-array/buffer-copy` entry relies on exactly that). So this row
   measures slice creation plus `toString()` conversion per view on cp3,
   against true views elsewhere. That asymmetry is the current shipped
   surface, not a choice to hide it; when `subarray` lands in the shipped
   binary, the cp3 entry should switch to it unchanged in workload.
2. **Setup differs.** There is no index-write on the shipped binary, so the
   cp3 entry builds the buffer from the pattern's 95-byte period
   (`31 * 95` is a multiple of 95, so the pattern repeats every 95 bytes):
   one 95-char period built with `String.fromCharCode`, repeated to cover
   8 MiB, converted with `Buffer.from`, and trimmed to exactly `BIG` with a
   single `slice`. This is setup only, outside the 5,000,000-view loop, and
   the bytes are identical to the direct fill every other entry runs.

## Omissions

None. All eight compute languages are present. (The suite's
`COMPUTE_LANGUAGES` has no dotnet row for compute cases, so there is nothing
to omit there.)

## Standalone verification (authoring pass)

Each entry was built and run once standalone on this machine (cp3 with the
shipped `build/windows-release/bin/cp3c.exe build src/index.cp3`; rust with
`--target x86_64-pc-windows-gnu`, the target the runner itself selects on
this box). Every entry printed exactly the expected two lines; single-run
walls were informational only (shared machine): cpp ~0.5 s, rust ~1.5 s,
go ~3.9 s, js ~1.5 s, python ~7.7 s, java ~0.3 s, cp3 ~1.2 s, goose ~0.3 s.
No language exceeded the ~20 s/run adjustment threshold (python's first run
under parallel load spiked to ~17 s; a rerun took ~7.7 s), so `VIEWS` stays
at 5,000,000.

## Run one by hand

From each language's folder (cp3 from its folder, with the shipped binary):

```bash
# cpp
g++ -std=c++20 -O3 -o zero-copy-buffer-slice.exe main.cpp
./zero-copy-buffer-slice.exe

# rust
rustc -C opt-level=3 main.rs -o zero-copy-buffer-slice.exe
./zero-copy-buffer-slice.exe

# go
go build -o zero-copy-buffer-slice.exe main.go
./zero-copy-buffer-slice.exe

# js
node main.mjs

# python
python main.py

# java
javac -d out Main.java && java -cp out Main

# goose
goose build -o zero-copy-buffer-slice.exe main.goose
./zero-copy-buffer-slice.exe

# cp3 (from this folder's cp3/ subdirectory, shipped binary)
../../../../../build/windows-release/bin/cp3c.exe build src/index.cp3
./.cp3/out/index.exe
```

The suite runs this case through `runner.py` (`compute_case_main` in
`benchmarks/runner/benchlib.py`) with `relpath` `memory/zero-copy-buffer-slice`;
the expected output above is the `expected` string there.

## Results

_Updated 2026-12-10T09:44:40 by `python benchmarks/runner/run_benchmark.py --only sse-stream-parser,json-stream-incremental,http-client-concurrent,prompt-context-builder,tokenizer-bpe,json-schema-validation,tool-dispatch,context-deduplication,embedding-cosine-search,binary-serialization,async-task-density,async-task-churn,state-hibernate-resume,actor-mailbox,actor-ping-pong,actor-broadcast,recursive-task-spawn,dag-scheduler,worker-transfer,durable-checkpoint,subprocess-streaming,runtime-soak,promise-chain,async-frame-capture,refcount-churn,cyclic-object-graph,zero-copy-buffer-slice,bounded-async-queue,async-cancellation,timer-density --reps 1`._

```text
  * zero-copy-buffer-slice  expected = 5000000
184935811 | cross-language checksum | median/best/p95 ms; CV = variation %
  lang    median ms  best ms  p95 ms  CV%        vs cp3  RSS MiB  bin KiB
  -----------------------------------------------------------------------
  cpp         181.9    181.9   181.9    -  7.21x faster     12.7       20
  goose       197.2    197.2   197.2    -  6.66x faster     12.3       57
  rust        215.0    215.0   215.0    -  6.10x faster     12.8      839
  go          359.4    359.4   359.4    -  3.65x faster     15.1     1750
  java        432.0    432.0   432.0    -  3.04x faster     54.2        1
  js          960.2    960.2   960.2    -  1.37x faster     51.0        -
  cp3        1312.6   1312.6  1312.6    -      baseline     22.9      538
  python     5561.2   5561.2  5561.2    -  4.24x slower     18.9        -
    +  output verified: 8/8 match oracle '5000000\n184935811'

gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 7.21x cpp (182 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 6.10x rust (215 ms), tripwire 1.20x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 3.65x go (359 ms), tripwire 1.00x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 1.37x js (960 ms), tripwire 1.00x
gate: BIG WARN (fix this): zero-copy-buffer-slice: cp3 1313 ms is 3.04x java (432 ms), tripwire 1.00x
```
