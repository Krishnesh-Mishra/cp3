---
title: "Text and binary data"
---

## String search

The `std/string` package selects StringZilla 5.3.2 (Apache-2.0) on Windows x64. An ordinary search can select it through generated code. The forward search used by `indexOf`, `includes` and repeated searches such as `split` and `replaceAll` checks the remaining suffix on each call.

- A needle of at least two bytes and a suffix of at least 256 bytes use `sz_find`.
- A single byte uses `memchr`. Shorter suffixes and targets without StringZilla use a prepared Horspool searcher when available or `string_view::find`.
- `lastIndexOf` searches a bounded window. With StringZilla, a nonempty needle uses `sz_rfind_byte` or `sz_rfind` regardless of window size. The portable path uses a reverse byte scan or `rfind`. Empty needles keep the ordinary boundary rules.

For `indexOf(needle)` and `lastIndexOf(needle)` without a position, a proven ASCII receiver and an eligible needle let the compiler return the byte offset directly. This works with the portable search too. For example, `"ab".repeat(200).lastIndexOf("ab")` returns 398. A search with an explicit position or an unproven receiver uses the ordinary code-point path. For example, `"éab".indexOf("ab")` returns 1 even though the match starts at byte 2. The [string operations inventory](../06-optimization-inventory/09-collections-and-text/02-string-operations.md) describes the proof and the `ascii-string-search.json` CLI case. The implementation lives in `src/std/string/include/cp3/std/string.hpp`.

## Text decoding and Base64

Buffer searches can also select StringZilla on Windows x64. They report byte offsets within the current view. For the search thresholds and simdutf's Latin-1 and binary conversion rules, see [Buffer search and Latin-1 conversion](../06-optimization-inventory/09-collections-and-text/03-binary-codecs.md#buffer-search-and-latin-1-conversion).

The `std/text` and `std/data` packages use simdutf 6.1.0 (Apache-2.0 or MIT). The Buffer header can also select the data package through generated code.

- **UTF-8.** `TextDecoder.decode` skips a leading byte order mark, validates the remaining bytes and copies valid text in one allocation. On malformed input, it copies the valid prefix and uses the scalar decoder to preserve replacement boundaries.
- **Base64.** `Buffer.from(text, "base64")` and `buffer.toString("base64")` use the bulk codec at 256 input bytes. The same threshold applies to Base64url. For encoding, count raw bytes. For decoding, count the encoded text. `toBase64` can select alphabet and padding directly. Short input, rejected input and vertical tabs or form feeds during decoding use the scalar codec so CP3 controls whitespace and errors.
- **UTF-16LE.** Buffer conversions can use simdutf from 64 input bytes on little-endian targets. UTF-8 input with a leading byte order mark takes the scalar path. Reading UTF-16LE requires aligned input and an even byte count. Failed conversions fall back to the scalar decoder, including replacement of lone surrogates.

The [buffer inventory](../06-optimization-inventory/09-collections-and-text/03-binary-codecs.md) covers the slice boundary cases in `base64-slices.cp3` and the separate SSSE3 hex kernels. See `src/std/text/include/cp3/std/text.hpp` and `src/std/buffer/include/cp3/std/buffer.hpp`.

## Regular expressions

PCRE2 10.49 (BSD-3-Clause with PCRE2 exception) handles `RegExp` and regex routes. On its 32nd match attempt, an engine tries to compile a private copy to machine code. Other readers can continue using the original pattern. A failed compilation leaves the interpreter in use. A JIT stack limit retries the same match in the interpreter.

See `src/runtime/src/core/regex.cpp` and the [JSON and regex inventory](../06-optimization-inventory/09-collections-and-text/04-json-and-regex.md).
