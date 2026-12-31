---
title: "String operations"
---

| Implemented | Eligibility and behavior |
| --- | --- |
| String iteration | In an eligible synchronous function, a string loop such as `for (const ch of s)` takes an owned snapshot of the source bytes and creates each bound string only when the loop reaches it. A `break` no longer materializes the remaining elements. Reassigning the source or saving an element is safe. Top-level, async, destructuring and assignment-target loops retain the eager path. Malformed byte sequences keep the same grouping. |
| Private staging array after join | A compiler-proven private string staging array, filled by recognized push loops, may release its backing storage after a synchronous built-in join (including a supported literal concatenation). The joined string owns its result. Alias, capture, later use, or unknown effects keep ordinary storage and lifetime. Releasing allocations does not guarantee lower process RSS. |
| Ordered string concatenation | String addition evaluates operands left to right. Chains of three or more emit one pre-sized result and use literal bytes directly. The runtime fills the result with a contiguous copy of each part where the standard library supports `resize_and_overwrite`. Before a later operand can change an earlier value, the compiler saves that value. A two-operand addition can grow its owned left buffer after evaluating the right operand. |
| Borrowed substring length | Immediate `slice(...).length` and `substring(...).length` consume a byte view within the same C++ expression. The view also works with a temporary receiver, whose lifetime covers the length read. Stored results still own their bytes. |
| Borrowed substring searches | Immediate `indexOf`, `lastIndexOf`, `includes`, `startsWith`, and `endsWith` on a slice or substring can borrow its bytes for a literal needle or when both operands are plain reads. A needle that can change the source requires an owned result. Index-producing searches [count UTF-8 start bytes](#utf-8-code-point-positions) before the match unless the compiler [proves the receiver is ASCII](#ascii-search-indices). |
| Joined text after a synchronous write | For a qualifying private join and adjacent built-in `fs.writeFileSync` proved to be the text's final use, only the joined text and the write are enclosed in the shortened scope. The write receives the same text, and errors still propagate through the original surrounding scope. Later reads or capture retain ordinary lifetime. |
| String self-append reuse | Proven `s = s + part` shapes append directly to the destination. Reads from aliases or shapes with observable evaluation-order differences use ordinary lowering. |
| Word-at-a-time ASCII scans | UTF-8 code-point scans can skip runs of ASCII bytes using word-sized checks. Multi-byte character boundaries still use the Unicode path. |
| Native indexed bytes | Integral subscripts keep exact bounds checks. The indexed result retains `f64` arithmetic, and native lengths use `usize`. |
| Shortest floating-point formatting | Dragonbox provides the significand and exponent. CP3 renders them using its existing text rules for numbers. Native integer formatting stays exact for values larger than a `f64` can represent. |

## ASCII search indices

Each ASCII byte represents one code point. When the compiler proves the receiver is ASCII, `indexOfAscii` and `lastIndexOfAscii` return the first or last matching byte offset directly. This skips the scan that counts code points before the match. A borrowed `slice` or `substring` inherits the proof from its source, and the index starts at zero within the view.

The compiler checks literal bytes at compile time. Repeating an ASCII literal with one ordinary argument preserves the proof even when the count is known only at runtime. The compiler tracks these values and their aliases through module-level `const` declarations by resolved binding. A parameter with the same name uses the ordinary search path.

The shortcut requires a non-optional search with one needle. The needle can be a string literal, a plain string identifier or an eligible borrowed range. Its contents can include non-ASCII bytes. Searches with an explicit position, other argument forms or an unproven receiver use the ordinary code-point path.

The CLI case `ascii-string-search.json` checks helper selection and results for repeated text, aliases, borrowed ranges, explicit positions, shadowed parameters and mutable strings. A miss returns `-1`. An empty needle matches at zero for `indexOf` and at the receiver's length for `lastIndexOf` when the position is omitted.

## UTF-8 code-point positions

On x86-64 builds with GCC or Clang outside MSVC mode, `countCodePointStarts` checks for both AVX2 and POPCNT at runtime. For each complete 32-byte block it subtracts the number of continuation bytes (`0x80` through `0xbf`) from 32. This preserves the byte rule for malformed input and partial views.

`codePointOffset` skips a block only when more than 32 positions remain. The existing word and byte loops locate the requested position, handle short tails and cover targets that lack either feature. The `character-access.cp3` fixture moves a multilingual suffix across block boundaries and checks how `indexOf` and `charAt` treat a leading run of continuation bytes.

## Template interpolation and append

When a template contains one interpolation and both surrounding text segments are empty, the formatter already produces the complete string. The compiler returns that result directly, retaining the usual type checks and evaluating the expression once.

In `s = s + suffix`, a template suffix can append in place when `s` is a plain string binding outside a shared cell. Every interpolation must be an identifier other than `s` with type `string`, `bool`, `f64` or a native integer. Calls, property reads and references to `s` keep the original prefix snapshot. For a chain of eligible additions, the compiler evaluates the suffixes in order before changing `s`.

The CLI case `template-primitive-append.json` checks the generated append, a template that reads its destination and a call that changes the prefix during interpolation.

## Decimal number methods

For finite values, `toFixed`, `toExponential`, `toPrecision` and base-10 `toString` use `std::to_chars` in `src/runtime/include/cp3/core/number.hpp`. The formatter writes into a local array and constructs the result string from the written bytes. Requested precision is capped at 100 digits. Fixed notation in `toPrecision` can require 105 fractional places at exponent −6. The array has room for those places, a sign, a decimal point and all 309 integer digits of a double.

Base-10 `toString` and `toFixed` at magnitudes of `1e21` or greater use general format with six significant digits. Scientific output from `toExponential` and `toPrecision` drops leading exponent zeros. Non-finite values keep their explicit spellings. The CLI case `decimal-format-boundaries.json` checks rounding, both exponent signs, negative zero, the `1e21` threshold and precision limits.

## Guarded byte reads

`parseTo<N>(s.charCodeAt(k))` compiles to a guarded direct byte read when the index path is proven integral, instead of the general checked `charCodeAt` lowering. The guard is part of the emitted code: an out-of-range index takes the ordinary checked path, so the parse result and its failure behavior are identical either way. When `N`'s range covers `[0, 255]` (every native integer except `i8`), the in-range arm converts the byte with a plain `static_cast` instead of the `checked::narrow` floating-point checks; the out-of-range arm keeps `narrow`, so failure behavior is bit-for-bit. On `hash-string-int` this took the median from 117 ms to 56 ms.

### Equality tests on byte codes

For a single unannotated `const byte = text.charCodeAt(i)`, `emitByteTestBinding` can replace the inferred `double` with an unsigned local. The receiver must be a string identifier and the call must take one ordinary argument. The block scan must find at least one read. Every read must be a direct `==`, `===`, `!=` or `!==` comparison with an integer literal from 0 through 255 on either side.

`charCodeForEquality` checks native integer indices directly and uses `charCodeAtView` for other indices. An invalid position produces the internal sentinel `256`. Like `NaN`, it compares unequal to every byte literal, so the admitted tests cannot observe the difference. A comparison with `256`, a self-comparison or an ordering test keeps the ordinary floating-point result for the entire binding.

Writes, captures, shadowing, suspension and unclassified syntax block the proof. The emitter also skips this rewrite in async bodies, with line mapping or integer mode enabled, or while a string snapshot is active. The CLI case `byte-equality.json` checks both generated representations and the results for ASCII, a high UTF-8 byte, empty input and out-of-range indices.

## Const-index appends

Appending a byte whose index is a compile-time constant — `s.append(t.charAt(c))` and the `s += t.charAt(c)` form — emits a direct byte append instead of materializing a one-character temporary string per iteration. This is the shape of byte-at-a-time string builders in parsers and hash loops. On `hash-string-int` the append fast paths, together with the reservation and borrowing work in [Escape analysis](/internal-engineering/06-optimization-inventory/01-escape-analysis), brought the median from 143 ms to roughly 65 ms on this host (single-host, noisy; treat as directional).

## Text kernels

ASCII case mapping uses an AVX2 path when the target supports it, with the scalar path otherwise — same bytes in, same bytes out, by construction. String searches from an offset skip the already-scanned prefix, and immediate searches on borrowed substrings are covered in [Borrowed substring searches](../06-memory/02-alias-and-borrow-analysis.md#stored-substring-views).

Stored substring results have a distinct lifetime proof in [Alias and borrow analysis](../06-memory/02-alias-and-borrow-analysis.md).

Source: `src/codegen/src/support/core/string_refs.cpp`, `src/std/string` and `src/runtime/src/core/runtime.cpp`.

## First match and storage reuse in replaceAll

`replaceAll` finds the first match before allocating output. An empty needle or a miss returns the input unchanged, moving a temporary and copying a named string. On a hit, the general path reserves room for the first replacement when it is at least as long as the needle. The scan reads the original bytes throughout, preserving non-overlapping matches even when the input also supplies the replacement.

## Expanding a single byte with replaceAll

For a one-byte needle and a longer replacement, AVX2 builds with `resize_and_overwrite` first check whether the needle occurs. On inputs of at least 256 bytes where even the worst-case expansion fits, the runtime counts matches in 32-byte blocks and writes unchanged runs and replacements into one exact-size result. Short tails use scalar comparisons. Other targets retain the general algorithm.

In 17 alternating Windows release pairs on one logical processor, `prompt-context-builder` went from 313.80 to 249.12 ms median with checksum `992524290`. Peak working set rose from 7.93 to 8.07 MiB. Treat this as a speed improvement with a small measured memory increase. Dense and sparse replacement probes fell from 140.54 to 54.96 ms and 143.69 to 59.70 ms. The short no-match probe fell from 119.46 to 93.00 ms. Both AVX2 and portable builds passed 11,010 binary string comparisons, including checks with the input reused as replacement text.
