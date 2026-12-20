---
title: Collection and text performance
---
## Arrays and collection lookups

| Implemented | Eligibility and behavior |
| --- | --- |
| Inline numeric array storage | The first four elements of eligible arrays fit in the managed storage object. Larger arrays spill into a growable contiguous buffer. |
| Scalar Array.copyWithin | Ordinary arithmetic and enum arrays move contiguous live elements overlap-safely without a temporary snapshot. Boolean and nontrivial elements retain their existing path. |
| Raw backing for typed arrays | `Uint8Array`, `Float64Array`, and other typed views use a contiguous `ArrayBuffer`. Element loads and stores use fixed-width copies, including views whose byte offset requires unaligned access. |
| Capacity and representation proofs | Counted pushes can reserve a bounded capacity. Proven local arrays of eligible classes store values directly, with read-only specializations for some small closed interface sets. See [Escape analysis](./01-escape-analysis.md). |
| Sparse counted pushes | A native integer loop that pushes only when its counter is divisible by a literal reserves for those indices. The count widens both endpoints and handles signed counters, inclusive or exclusive bounds, and empty ranges. Other eligible loops keep the ordinary upper-bound reservation. |
| Stable native sorting | Default ascending sort can use counting sort when a native integer range is narrow enough. Other shapes use the regular stable sort path. `parallelSort` uses the oneTBB backend for eligible work. |
| Numeric callback fusion | An eligible `map`/`filter`/`reduce` sequence visits each source value without allocating the intermediate arrays. The compiler needs pure numeric callbacks and a seed that is safe to read early. Errors follow eager phase order. |
| Dense Map/Set tables | Tables use per-process seeded bucket hashing with insertion order maintained separately. Keys up to 16 bytes hash inline (seed read plus a splitmix64 avalanche over xor-folded key bytes, same domain tags as before); longer keys keep the XXH3 path. The seed initializes on first use. Map grows its hash index on demand. Stored keys cache their hash alongside the entry (in the key half of the dense entry pair), so growth, rehash, compaction, and erase-backfill never recompute a stored key's hash; probes still hash the external key once. Sets allocate their index lazily on first insert. |
| Text decoding | Valid UTF-8 decodes in one allocation + one copy (no speculative reserve); invalid input bulk-copies the valid prefix at the first-error position and resumes scalar decoding on run flushing with periodic SIMD revalidation. |
| Streaming JSON scan | The incremental parser's string fast-scan bounds the backslash search by the closing quote and skips SIMD scanning on short remainders; all-wildcard path patterns match by depth alone (no path materialization); per-object duplicate-key sets are pooled across frames instead of allocated per object. |
| Single-copy Map keys | Map keeps each key in the dense table and stores its entry position in insertion order. Deletion repairs the position of the entry moved into the empty slot. Compaction allocates its replacement order vector before updating entry positions. Ordered enumeration reads entries directly. |
| Single-copy Set keys | Set uses the ordered table with an empty payload and compacts its order vector in place. String Set entries grow in fixed-size blocks, with the first value block allocated on insertion. Scalar Sets keep contiguous entry storage. |
| Counted Map and Set reservation | A native integer loop with a known bound and one insertion per distinct counter value can reserve its index and insertion-order storage before filling. The runtime applies the hint only to an empty collection with at least 128 entries remaining. |
| Concurrent standard-library `Queue` | moodycamel backs the queue with explicit bookkeeping for exact size and a cached head for `peek`. |

Set insertion keeps the order vector and index aligned when copying a key fails. A failed index insertion rolls back the newly appended value before the error propagates.

Array assignment copies a handle to the same array. Writes through an alias update that array, including when the handle came from a function return or an enclosing scope. Inline element storage lives in the shared array object, so it preserves this behavior.

In ten paired Windows release runs, removing the eager Map reserve improved `small-map-churn` from 67.5 to 44.5 ms and `map-churn` from 54.6 to 46.4 ms. `word-frequency` measured 162.6 ms before and 158.8 ms after. The small-map benchmark exercises empty maps and maps of one to four keys. The other two exercise a large growing table and repeated lookups in an already populated table.

Open work includes borrowing keys for lookup, proving final array sizes, and widening checked access proofs. Set retains its initial bucket reserve. [Collection candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#strings-collections-promises-and-runtime-structures)

### Counted-source streaming

For an eligible top-level native `i64` range, the compiler passes the original bounds directly to the fused pipeline. The matcher requires an empty `const` array, a declared `let` counter, a strict comparison against an immutable bound, one push of the current index, and an increment by one. The immediately following initializer must use the array as its only pipeline input. A second observation of the array, an alias, or a pipeline callback outside the existing purity rules keeps the materialized path.

The compiler still leaves the counter at its final value. An initially empty range keeps the original value. The runtime uses the same phase-order logic for ranges and arrays, so a later `map` failure takes precedence over an earlier interleaved `filter` or `reduce` failure, as it would in separate eager passes.

In ten paired Windows release runs, `closure-capture` fell from 86.9 to 47.1 ms and peak RSS from 83.4 to 6.9 MiB. This optimization covers a strict top-level shape. Function-local sources and other loop shapes still use the ordinary array representation.

## Strings and data codecs

| Implemented | Eligibility and behavior |
| --- | --- |
| String iteration | In an eligible synchronous function, a string loop such as `for (const ch of s)` takes an owned snapshot of the source bytes and creates each bound string only when the loop reaches it. A `break` no longer materializes the remaining elements. Reassigning the source or saving an element is safe. Top-level, async, destructuring and assignment-target loops retain the eager path. Malformed byte sequences keep the same grouping. |
| Private staging array after join | A compiler-proven private string staging array, filled by recognized push loops, may release its backing storage after a synchronous built-in join (including a supported literal concatenation). The joined string owns its result. Alias, capture, later use, or unknown effects keep ordinary storage and lifetime. Releasing allocations does not guarantee lower process RSS. |
| Ordered string concatenation | String addition evaluates operands left to right. Chains of three or more emit one pre-sized result and use literal bytes directly. The runtime fills the result with a contiguous copy of each part where the standard library supports `resize_and_overwrite`. Before a later operand can change an earlier value, the compiler saves that value. A two-operand addition can grow its owned left buffer after evaluating the right operand. |
| Borrowed substring length | Immediate `slice(...).length` and `substring(...).length` consume a byte view within the same C++ expression. The view also works with a temporary receiver, whose lifetime covers the length read. Stored results still own their bytes. |
| Borrowed substring searches | Immediate `indexOf`, `lastIndexOf`, `includes`, `startsWith`, and `endsWith` on a slice or substring borrow its bytes when the needle is a string literal. Other needles keep the owned result because evaluating them can change the source. Index-producing searches count UTF-8 start bytes a machine word at a time. |
| Joined text after a synchronous write | For a qualifying private join and adjacent built-in `fs.writeFileSync` proved to be the text's final use, only the joined text and the write are enclosed in the shortened scope. The write receives the same text, and errors still propagate through the original surrounding scope. Later reads or capture retain ordinary lifetime. |
| String self-append reuse | Proven `s = s + part` shapes append directly to the destination. Reads from aliases or shapes with observable evaluation-order differences use ordinary lowering. |
| Word-at-a-time ASCII scans | UTF-8 code-point scans can skip runs of ASCII bytes using word-sized checks. Multi-byte character boundaries still use the Unicode path. |
| Native indexed bytes | Integral subscripts keep exact bounds checks. The indexed result retains `f64` arithmetic, and native lengths use `usize`. |
| Bulk Base64 and UTF-8 validation | simdutf handles bulk Base64 and text decoder validation. CP3 preserves the public codec and invalid-input behavior. |
| Buffer benchmark coverage | `zero-copy-buffer-slice` reads three bytes per shared view with `readUInt8`. Historical timings included string conversion. Compare runtime versions using the same entry. `buffer-copy` still creates a fresh 64 KiB result on every rotation. |
| Direct hex decode | Both the bulk decoder and scalar fallback allocate the final Buffer payload. Odd lengths and invalid digits retain their original diagnostics. In nine paired Windows release runs, 32 decodes of 8 MB of mixed-case hex took 150.4 → 133.8 ms median. Peak working set fell from 20.7 to 16.8 MiB. |
| Direct Base64 decode | Both alphabets decode into Buffer storage. Before returning, CP3 copies oversized heap results into a right-sized allocation so whitespace cannot pin a large scratch buffer. A Windows release probe decoding 8 MB of Base64 64 times took 123.4 → 100.1 ms median over nine paired runs. Peak working set fell from 24.5 to 18.7 MiB. |
| Explicit UTF-8 input | `Buffer.from(text, "utf8")` and `"utf-8"` use the same single copy as the default factory. The result owns its bytes, including embedded zeros. In nine paired Windows release runs, 64 conversions of an 8 MB string took 105.2 → 40.3 ms median and peak working set fell from 28.3 to 20.6 MiB. |
| Buffer search needles | `indexOf`, `lastIndexOf` and `includes` borrow a Buffer needle for the synchronous search. Overlapping views are safe because neither range is written. A Windows release probe doing 256 searches with a 3,999,999-byte slice took 161.8 → 55.4 ms median over nine paired runs. Peak working set was about 20.6 MiB in both builds. |
| Base64 output options | At 256 bytes and above, `toBase64` with options selects the alphabet and padding in simdutf. This avoids rewriting the whole output for URL-safe encoding. A 64-encode Windows probe over a 7,999,998-byte slice took 295.4 → 70.5 ms median at 30.9 MiB. `buffer_base64_slice_boundaries` checks both alphabets and padding around the cutoff. |
| Unsigned byte access | `readUInt8` checks native integer offsets with one unsigned comparison. Fractional offsets retain the original truncation and range checks. `writeUInt8` converts through `uint8_t` so 128–255 remain valid on signed-char platforms. With that write correction on both sides, `buffer-move` took 48.0 → 34.5 ms at 13.4 MiB in nine paired Windows release runs. |
| Borrowed Base64 input | Both scalar and simdutf encoders read the current Buffer range synchronously, including slices. Only the encoded string escapes. A Windows release probe encoding a 7,999,998-byte slice 64 times took 89.2 → 45.9 ms median over nine paired runs. Peak working set stayed at 30.9 MiB. The handwritten `base64-hex` case does not use these APIs. |
| Shortest floating-point formatting | Dragonbox provides the significand and exponent. CP3 renders them using its existing text rules for numbers. Native integer formatting stays exact for values larger than a `f64` can represent. |
| Native JSON engines | simdjson parses, and glaze supports writing. Typed builders and JSON regression cases cover exact numeric values and record construction. |
| Hot regex JIT | PCRE2 prepares JIT code after 32 match attempts. Cold patterns and cases that cannot use the JIT use the interpreter. |

Open work includes direct-to-buffer number formatting and measured bulk hex, Unicode, and string-search improvements. Compare short inputs and bulk inputs separately before changing dispatch thresholds. See [Runtime libraries](../05-runtime-libraries.md) and the [library audit](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#library-potential-audit-vendored-but-underused).
