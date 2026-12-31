---
title: "JSON and numbers"
---

## Reading a document

`JSON.parse<T>` and the typed file readers can use simdjson 5.1.1 (Apache-2.0). The driver compiles its single source file alongside `src/std/json/parse.cpp` when a reader or verifier needs the engine. The parser is local to the thread. CP3's builders consume its document views during the parse and copy out the values they need. A later parse can reuse the parser's storage.

The engine scans the structure, decodes strings and reads numbers. CP3 checks the requested shape and rejects duplicate keys, including keys in fields the builder skips. The build preserves bare `-0` as a floating-point value. On an engine error, unsupported number or duplicate key, the handwritten reader can recover the value or produce the canonical `ParseError` and byte offset.

The streaming API uses an incremental scanner to handle chunk boundaries and match paths. A record slice already validated by that scanner can skip the second duplicate-key walk. See [Incremental JSON path matching](../06-optimization-inventory/streaming-json.md) and the `stream-prefix.cp3` and `file-and-typed-values.cp3` cases.

## Writing a document

`JSON.stringify` can write known shapes and scalars directly. For dynamic values, the writer in `src/std/json/include/cp3/std/json_write.hpp` uses Glaze 9.1.0 (MIT) for JSON output. CP3 controls layout, escaping where required and number text. The file writers use the same serialization rules. Glaze's other formats are outside this integration.

## Decimal input

The handwritten JSON reader validates each number token before passing its exact span to fast_float (Apache-2.0, commit `6a3fabc3`). The reader preserves JSON number conversion rules, including signed zero. Checked `parseTo<f32>(text)` and `parseTo<f64>(text)` use the same header with different acceptance rules.

The driver enables the checked path when generated code calls `floatingFromText` and the SDK supplies fast_float. Under round-to-nearest, a decimal starting with a digit or dot after whitespace and an optional sign qualifies if the parser consumes the entire trimmed input and returns a nonzero value without error.

The runtime parses to `double` before narrowing to `f32` to preserve both rounding steps. Zero, partial matches, hexadecimal text, other rounding modes and missing headers use `std::strtod`. Binary and octal prefixes use the integer parser. The checked runtime still distinguishes invalid syntax from range errors and checks whether a decimal integer survives conversion exactly. See `src/runtime/include/cp3/core/checked.hpp` and the [checked input cases](../06-optimization-inventory/04-numeric-fast-paths.md#checked-floating-point-input).

## Shortest decimal output

For ordinary number formatting, CP3 writes integral magnitudes up to 2²⁴ for `f32` and 2⁵³ for `f64` directly. Dragonbox 1.1.3 (BSL-1.0) supplies the shortest round-tripping significand and exponent for other finite, nonzero magnitudes. CP3 sets the sign, decimal point and exponent spelling and handles zero, infinities and NaN separately.

The runtime preserves the source width. For example, `0.1` stored as `f32` can print as `0.1` without exposing its longer expansion as a double. Explicit precision methods use their own formatting rules. See `src/runtime/src/core/runtime.cpp` and [Decimal number methods](../06-optimization-inventory/09-collections-and-text/02-string-operations.md#decimal-number-methods).
