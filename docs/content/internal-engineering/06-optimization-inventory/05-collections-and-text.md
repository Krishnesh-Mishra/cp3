---
title: "Collection and text performance"
---

The collections chapter covers compiler lowerings and runtime kernels for these values.

## Arrays and collection lookups

Arrays and ordered hash tables use specialized storage and update paths. See [Arrays, maps and sets](./09-collections-and-text/01-arrays-and-maps.md).

## Counted-source streaming

A single-use counted producer can feed a fused reduction. See [Loop fusion and source streaming](./07-loops-and-arithmetic/03-fusion-and-streaming.md).

## Strings and data codecs

PCRE2 can compile the pattern after 32 match attempts. The interpreter handles cold patterns and cases where JIT is unavailable. See [JSON and regular expressions](./09-collections-and-text/04-json-and-regex.md).
