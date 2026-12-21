---
title: "JSON and regular expressions"
---

## JSON scanning

The incremental parser bounds its backslash search by the closing quote and uses a scalar path on short remainders. Each open container records whether its path matches the requested prefix. A child checks only its next segment when its parent matches. Wildcards skip key and index formatting, while validation still covers the entire input. Duplicate-key tracking reuses per-object storage across frames. simdjson supplies parsing and Glaze supports writing on the relevant JSON paths.

See [Incremental JSON path matching](../streaming-json.md) for the prefix algorithm and its measurements.

## Regular expression compilation

PCRE2 can prepare native JIT code for a pattern after 32 match attempts. Cold patterns use the interpreter, as do cases where JIT compilation is unavailable. Reuse of compiled patterns amortizes the preparation cost.

Source: `src/std/json/include/cp3/std/json_stream.hpp` and `src/runtime/src/core/regex.cpp`. See [Runtime libraries](/internal-engineering/05-runtime-libraries) for integration details.
