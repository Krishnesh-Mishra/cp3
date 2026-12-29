---
title: "JSON and regular expressions"
---

## JSON scanning

The incremental parser bounds its backslash search by the closing quote and uses a scalar path on short remainders. Each open container records whether its path matches the requested prefix. A child checks only its next segment when its parent matches. Wildcards skip key and index formatting, while validation still covers the entire input. Duplicate-key tracking reuses per-object storage across frames. simdjson supplies parsing and Glaze supports writing on the relevant JSON paths.

See [Incremental JSON path matching](../streaming-json.md) for the prefix algorithm and its measurements.

## Regular expression compilation

PCRE2 can prepare native JIT code for a pattern after 32 match attempts. Cold patterns use the interpreter, as do cases where JIT compilation is unavailable. Reuse of compiled patterns amortizes the preparation cost.

## Direct RegExp result lengths

For an immediate `re.exec(text).length` or `re.match(text).length`, the compiler selects `execLength` or `matchLength` without building the result array or its strings. The call takes one argument without spread or optional chaining. Stored results and `String.match` retain their ordinary paths.

No match gives zero. A successful `exec` or non-global `match` counts the whole match and every capture slot, including unmatched optional groups. Global `match` counts whole matches only. The general scan advances past empty matches and preserves global and sticky cursor behavior.

### Counting fixed-width alternatives

PCRE2 still compiles and validates the pattern. For `matchLength` with exactly the `g` flag, `fixedAlternativeCount` can count nonempty alternatives of equal width in one Shift-And pass. The pattern may contain up to 256 bytes and 64 matching positions across all alternatives. Each position accepts an ASCII letter, digit, underscore, space or a nonempty bracket class listing those bytes.

The subject must contain at least 4,096 bytes. The runtime checks PCRE2's starting-byte bitmap against up to 16 bytes from the start of each quarter. At least 16 candidate starts across the sample qualify. A missing bitmap, sparse candidates or unsupported syntax keeps the general scan. The sample only selects the algorithm.

Equal widths ensure the first match to end also starts earliest. The scan counts simultaneous matches once and clears its active bits after each match to prevent overlap. It resets `lastIndex` to zero. The CLI case `regex-literal-count.json` checks cursor reset, overlap, the 64-position boundary and fallbacks for unequal widths, ranges, captures and additional flags.

Source: `src/std/json/include/cp3/std/json_stream.hpp`, `src/codegen/src/emit/misc/regex.cpp` and `src/runtime/src/core/regex.cpp`. See [Runtime libraries](/internal-engineering/05-runtime-libraries) for integration details.
