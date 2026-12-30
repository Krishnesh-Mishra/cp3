---
title: "Incremental JSON path matching"
---

## JSON reader selection

The native build selects `parse.cpp` and `simdjson.cpp` together when generated code contains a reader marker from `src/std/json/native.hpp`. These markers cover parsing, verification, streaming, network response decoding and the shared request body parser for JSON and URL-encoded middleware. A writer-only program uses the header-only serializer and skips both object files. Checked decimal input selects `fast_float` independently.

All three CLI cases passed with `.\cp3dev.cmd test cli -- --command-filter numeric-backend`. The verbose build output showed neither backend for `numeric-backend-writer`, both reader objects alone for `numeric-backend-reader` and only the floating-point backend for `numeric-backend-decimal`. The `stdlib/json` and `network/http-client-and-server-integration` cases also passed.

## Match one segment per value

In `src/std/json/include/cp3/std/json_stream.hpp`, every open container stores one flag indicating whether its path matches the corresponding prefix. The stack size gives the depth. A child checks only the next segment when its parent matches. Closing a container restores the parent's match state automatically.

Object keys already live in the duplicate-key list, so the scanner uses the most recent key during the comparison. Array indices are formatted only for literal segments. A wildcard needs neither a key copy nor an index string. The scanner still validates all input, including duplicates outside the selected path. No view into the caller's chunk survives a write.

## Verification

`json_stream_prefix` covers split keys, nested wildcards, sibling paths, a zero-padded object key versus an array index, and errors in an unselected branch. Both standard JSON execution fixtures also passed.

The Windows release benchmark `json-stream-incremental` produced `647211,120000` with both implementations. Three batches of nine alternating pairs gave the following process medians under varying host load.

| Batch | Previous | Prefix flag |
| --- | ---: | ---: |
| 1 | 282.2 ms | 267.5 ms |
| 2 | 150.7 ms | 145.2 ms |
| 3 | 185.8 ms | 155.6 ms |

Peak working set was about 33.2 MiB for both builds. Removing two strings per open frame reduces scanner state, with little effect on process peaks for shallow documents.

## Scan for quotes and backslashes together

On SSE2 targets the scanner checks the first 16 available bytes of an ordinary string span for both delimiters at once. Only the earliest match matters. If the block has no delimiter, the bounded library search starts after the block. The scanner never reads across the supplied chunk boundary. Short tails, escapes and pending surrogate handling continue through the state machine.

Two batches of nine alternating Windows release pairs on `json-stream-incremental` took 116.1 → 107.2 ms and 113.5 → 100.1 ms median. Both builds peaked near 33.2 MiB. Both JSON execution fixtures passed. A separate raw-slice check varied the key and string padding from 0 through 64 bytes and split each document at every byte boundary. Both the SSE2 and portable paths reproduced the two expected records at every split.

## Build signed 64-bit arrays directly

The typed record builder in `src/std/json/parse.cpp` writes simdjson integer elements into the final CP3 array for `i64[]` fields. This avoids staging a tagged integer vector and a second vector of converted values. The builder defers unsigned overflow until the scan finishes. A later non-number still produces the type error first, and floating tokens still trigger the exact-text fallback. Other integer widths keep the tagged conversion path. The `json_direct_i64_array` fixture checks the limits, empty input and diagnostic order.

In 41 alternating Windows release pairs, `json-parse-large` peak working set fell from 12.47 to 10.89 MiB with effectively flat wall time (26.73 and 26.77 ms). `json-roundtrip` took 55.76 and 55.44 ms. Two more batches of 17 pairs on one logical processor measured 25.32 → 25.32 and 22.33 → 21.22 ms for the large document, and 45.97 → 43.31 and 42.23 → 40.20 ms for round trips. Both checksums matched. The most consistent benefit was lower peak memory on large arrays.
