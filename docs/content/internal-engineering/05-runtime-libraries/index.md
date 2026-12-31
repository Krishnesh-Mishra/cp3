---
title: "Runtime libraries"
---

A CP3 operation can select a native library without an explicit import. For example, a string search can select StringZilla on Windows x64. The search still has to pass a size check before the runtime calls the library. A shorter search in the same program can use a different implementation.

Use `cp3c build --show-runtime` in a project to inspect the selected runtime sources and headers. The first build creates the mirror in `.cp3/build/_runtime/`. Later builds reuse an existing mirror, so check its age when comparing builds. The pages below explain when the generated program calls each backend.

## Libraries in use

| Operation | Library | Details |
| --- | --- | --- |
| Allocation and linking | mimalloc | [Build and allocation](./01-build-and-allocation.md) |
| String search, UTF-8, Base64 and regular expressions | StringZilla, simdutf, PCRE2 | [Text and binary data](./02-text-and-binary-data.md) |
| JSON documents, checked decimal input and shortest output | simdjson, Glaze, fast_float, Dragonbox | [JSON and numbers](./03-json-and-numbers.md) |
| Key lookup, public checksums and array ordering | unordered_dense, xxHash, Timsort, x86-simd-sort | [Collections and sorting](./04-collections-and-sorting.md) |
| Queues, worker messages and parallel operations | moodycamel concurrentqueue, Rigtorp SPSCQueue, oneTBB | [Tasks and workers](./05-tasks-and-workers.md) |
| I/O, HTTP, WebSockets, TLS, compression and cryptography | libuv, uWebSockets, uSockets, OpenSSL, zlib, Brotli, libsodium | [Network and cryptography](./06-network-and-crypto.md) |

[Library evaluations](./07-library-evaluations.md) records the alternatives considered for this release, including the workload comparisons and the decisions based on semantics or platform support.

The [optimization inventory](../06-optimization-inventory/index.md) covers compiler proofs, runtime guards and regression cases. The [vendoring manifest](https://github.com/Krishnesh-Mishra/cp3/blob/master/vendor/third_party/MANIFEST.md) records dependency pins, licenses and build recipes. For the active selection rules, check the native package declarations and the build driver.
