---
title: "Buffers and codecs"
---

| Implemented | Eligibility and behavior |
| --- | --- |
| Direct string encoding | `Buffer.from(text).toString(encoding)` encodes the string's UTF-8 bytes synchronously without allocating the temporary Buffer when the encoding is a literal `"base64"`, `"base64url"`, `"base64Url"` or `"hex"`. Both methods take one argument and require direct, non-optional access to the unshadowed built-in. The input must be a known string. Spread arguments, binary expressions, dynamic encodings and other call shapes keep their existing lowering. |
| Bulk Base64 and UTF-8 validation | simdutf handles bulk Base64 and text decoder validation. CP3 preserves the public codec and invalid-input behavior. |
| Explicit UTF-8 input | `Buffer.from(text, "utf8")` and `"utf-8"` use the same single copy as the default factory. The result owns its bytes, including embedded zeros. In nine paired Windows release runs, 64 conversions of an 8 MB string took 105.2 → 40.3 ms median and peak working set fell from 28.3 to 20.6 MiB. |
| Buffer search needles | `indexOf`, `lastIndexOf` and `includes` borrow a Buffer needle for the synchronous search. Overlapping views are safe because neither range is written. A Windows release probe doing 256 searches with a 3,999,999-byte slice took 161.8 → 55.4 ms median over nine paired runs. Peak working set was about 20.6 MiB in both builds. |
| Base64 output options | At 256 bytes and above, `toBase64` with options selects the alphabet and padding in simdutf. This avoids rewriting the whole output for URL-safe encoding. A 64-encode Windows probe over a 7,999,998-byte slice took 295.4 → 70.5 ms median at 30.9 MiB. `buffer_base64_slice_boundaries` checks both alphabets and padding around the cutoff. |
| Unsigned byte access | `readUInt8` checks native integer offsets with one unsigned comparison. Fractional offsets retain the original truncation and range checks. `writeUInt8` converts through `uint8_t` so 128–255 remain valid on signed-char platforms. With that write correction on both sides, `buffer-move` took 48.0 → 34.5 ms at 13.4 MiB in nine paired Windows release runs. |
| Borrowed Base64 input | Both scalar and simdutf encoders read the current Buffer range synchronously, including slices. Only the encoded string escapes. A Windows release probe encoding a 7,999,998-byte slice 64 times took 89.2 → 45.9 ms median over nine paired runs. Peak working set stayed at 30.9 MiB. The handwritten `base64-hex` case does not use these APIs. |

| Vector hex encode | SSSE3 targets map high and low nibbles through a register lookup and interleave the results. The pair table handles tails and other architectures. In nine paired Windows release runs, 24 encodes of a 7,999,998-byte slice took 121.2 → 98.3 ms median at 36 MiB. Timings varied under concurrent load. |
| Vector hex decode | When the compile target guarantees SSSE3, validate 16 digits and combine adjacent nibbles into eight bytes. Other targets and tails use the portable decoder. Invalid input still reaches the scalar diagnostic. The 32 × 8 MB Windows decode probe took 147.9 → 48.3 ms median at about 16.8 MiB. Both target configurations passed all 256 byte values at 40 input positions. |
| Buffer benchmark coverage | `zero-copy-buffer-slice` reads three bytes per shared view with `readUInt8`. Historical timings included string conversion. Compare runtime versions using the same entry. `buffer-copy` still creates a fresh 64 KiB result on every rotation. |
| Direct hex decode | Both the bulk decoder and scalar fallback allocate the final Buffer payload. Odd lengths and invalid digits retain their original diagnostics. In nine paired Windows release runs, 32 decodes of 8 MB of mixed-case hex took 150.4 → 133.8 ms median. Peak working set fell from 20.7 to 16.8 MiB. |
| Direct Base64 decode | Both alphabets decode into Buffer storage. Before returning, CP3 copies oversized heap results into a right-sized allocation so whitespace cannot pin a large scratch buffer. A Windows release probe decoding 8 MB of Base64 64 times took 123.4 → 100.1 ms median over nine paired runs. Peak working set fell from 24.5 to 18.7 MiB. |

## Buffer search and Latin-1 conversion

On Windows x64, Buffer search calls select StringZilla. Forward searches use it for multi-byte needles when at least 256 bytes remain. Reverse searches use it for nonempty needles when the bounded search window spans at least 256 bytes. The window includes the full needle at the last permitted start and never extends beyond the view. Empty needles retain their offset rules. Shorter searches and unsupported targets use the existing byte operations.

With simdutf enabled, Latin-1 and binary conversions use bulk conversion from 64 input bytes. ASCII encoding uses the same low-byte rule. If a UTF-8 input is malformed or contains a scalar above U+00FF, the scalar encoder preserves replacement and truncation behavior. ASCII decoding still masks the high bit.

The execution suite's `data.buffer-allocation-and-encoding` section covers slice boundaries, negative offsets, NULs, high bytes and malformed text.

## Direct byte movement

For `bytes[i] = value` with a native integer index and a floating-point value, `bufferIndexWrite` checks the integer against the current view length. Negative and out-of-range indices leave storage unchanged. A value in `[0, 256)` converts directly through `uint8_t`. Other values go through `setByte`. The assignment returns the original value, so storing `255.75` writes byte `255` and evaluates to `255.75`.

`setByte` leaves the byte unchanged for `NaN` and stores zero for either infinity or finite values outside the signed 64-bit range, avoiding an out-of-range integer conversion. The CLI case `byte-index.json` checks fractional values, wrapping, `NaN`, both signs of infinity and `1.0e30`, and both ends of a shared subarray.

`Buffer.copy` clamps ranges before an overlap-safe move, including between slices of one backing store. Buffer construction from strings, blobs or buffers copies directly into independently owned storage. Numeric CP3 arrays convert element by element without staging a native vector.

Valid UTF-8 decoding allocates once and copies once. The malformed-input path copies the valid prefix reported by the SIMD validator and continues with the scalar decoder and periodic revalidation. TextEncoder can allocate uninitialized output storage when every byte will be overwritten before exposure.

Source: `src/std/buffer/include/cp3/std/buffer.hpp`, `src/std/text/include/cp3/std/text.hpp` and `src/language/typed-arrays/include/cp3/array_buffer.hpp`.
