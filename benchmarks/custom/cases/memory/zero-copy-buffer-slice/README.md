# zero-copy-buffer-slice - 5,000,000 length-128 views over one 8 MiB buffer

Contrast with `dsa-array/buffer-copy`: that case builds a fresh *owning*
64 KiB buffer on every iteration (allocation + copy + reassembly). This case
builds one buffer, then creates 5,000,000 *views* of length 128 into it and
reads three bytes from each. Each view shares its backing storage.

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
| cp3 | built-in `Buffer` | `buf.slice(start, end)` shares the allocation. Three `readUInt8` calls read the selected bytes. |

## CP3 setup and historical results

CP3 repeats the 95-byte period and trims to 8 MiB before the loop. This
produces the same bytes as the per-index formula above. The earlier entry
materialized a string per view to use `charCodeAt`. Timings from that entry
include conversion work and should be reported separately.

## Omissions

None. All eight compute languages are present. (The suite's
`COMPUTE_LANGUAGES` has no dotnet row for compute cases, so there is nothing
to omit there.)

## Standalone verification (original entry with string conversion)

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
./cp3dev compiler -- build benchmarks/custom/cases/memory/zero-copy-buffer-slice/cp3/src/index.cp3
./.cp3/out/index.exe
```

The suite runs this case through `runner.py` (`compute_case_main` in
`scripts/benchmarks/custom/benchlib.py`) with `relpath` `memory/zero-copy-buffer-slice`;
the expected output above is the `expected` string there.
