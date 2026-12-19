# buffer-move: overlapping and disjoint byte windows

Move ranges in two fixed 4 MiB byte buffers. Unlike `buffer-copy`, which
rotates data through string-based reassembly in CP3, this task measures
overlap-safe in-place byte moves. Both initialization and checking are
inside the timed executable; there is no external data or file I/O.

Start with zero-filled buffers A and B. At every 127th offset `i` in A,
set the byte to `1 + (i / 127) % 251` (integer division). At every
131st offset in B, set it to `1 + (i / 131) % 249`. For steps
`k = 0..511`, move `w = (256 + 29*k % 1024)*1024` bytes. Set
`p = 37*k % 4096`, `d = 1 + 911*k % 65536` and `h = 2 MiB`.

| k mod 4 | Source | Destination | Case |
|---|---|---|---|
| 0 | A[p] | A[p+d] | Overlap to the right |
| 1 | B[p+d] | B[p] | Overlap to the left |
| 2 | A[p] | A[h+p] | Disjoint ranges of one buffer |
| 3 | A[h+p] | B[p] | Separate buffers |

Each move must behave as if it read the source *before* writing any
destination byte. All ranges fit and destination lengths match. After
each move write `1+k%251` at A[`65537*k%size`] and `1+3*k%249` at
B[`32771*k%size`]. This keeps later moves data-dependent.

Print a position-weighted checksum of **all** bytes of A, then B:
`sum(byte[i] * (1 + i % 251))`. The oracle below was computed with
[`reference.py`](reference.py), an untimed reference using a snapshot copy of each source range and a position-grouped checksum.

```text
257668282
383339895
```

| Language | Standard primitive |
|---|---|
| CP3, Node.js | Buffer.copy |
| C++ | std::memmove |
| Rust | slice::copy_within; copy_from_slice across independent buffers |
| Go | copy over byte slices |
| Java | System.arraycopy |
| Python | contiguous writable memoryview slice assignment |
| Goose | grow-shrink byte arrays; direction-aware byte copy for self moves, `std.copy_into` across arrays |

The rows compare byte content and public semantics, not an identical allocator
or GC. No retained-RAM claim follows from a process high-water mark. The vendored
Goose compiler is a Windows executable; an environment without an appropriate
Goose toolchain must report that row as not run, not as zero or a predicted time.

```sh
python benchmarks/custom/runner/run_benchmark.py --only dsa-array/buffer-move
```
