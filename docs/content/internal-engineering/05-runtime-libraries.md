---
title: Runtime libraries
---
CP3 does not reimplement the hot paths, parsers, or protocol stacks. Every problem in a systems language that requires a specialized implementation — TLS, cryptography, HTTP parsing, regular expressions, JSON parsing and serialization, UTF-8 validation, and concurrent maps — is assigned to a **pinned, static-vendored, in-git** native library that the generated executable links directly. Nothing is fetched at build time, nothing depends on the user's system libraries, and the same bytes ship in every installer.

This chapter lists the libraries used by CP3, the libraries deliberately not used, and the integration of each library.

## The vendoring model

- All prebuilt dependencies live in `vendor/third_party/<lib>/`, pinned by version + commit SHA + SHA-256 in `vendor/third_party/MANIFEST.md`. Archives per target platform triple (`windows-x64`, `windows-arm64`, `linux-x64`, `linux-arm64`) are committed to the repository — `vendor/third_party/build.ps1` rebuilds them from source.
- Generated programs link the vendored archives **statically at program link time** (D70). The compiler binary `cp3c` itself links none of them.
- Installers stage only the `third_party` trees that some native row references — nothing else is shipped.
- There is no `FetchContent`, no git submodules, no system-library discovery: reproducible bits are the contract.

## Libraries in use

| Library | Pinned version | License | What it powers |
| --- | --- | --- | --- |
| **libuv** | v1.53.0 | MIT | The I/O reactor. Backing the loop for `std/io` (fd readiness), `std/network` (TCP/UDP/DNS/fetch transport, timers via the shared loop), `std/fs`, `std/os`, `std/process`, `std/readline`, and `std/json`'s file API. One per-thread loop, subordinate to CP3's own `EventLoop` — see [Async non-blocking I/O](./06-optimization-inventory/02-async-and-promises.md). |
| **uWebSockets + uSockets** | v20.80.0 | Apache-2.0 | HTTP/1.1 serving and WebSocket handshakes and framing on libuv. TLS uses `uWS::SSLApp` with OpenSSL. `UWS_NO_ZLIB` disables WebSocket per-message compression. HTTP response compression uses a separate middleware. |
| **OpenSSL** | 3.5.5 | Apache-2.0 | TLS everywhere: `https://` fetch, `wss://` WebSockets, `createServer({ tls })`, `createTlsServer`. Wired as a **memory-BIO** engine — libuv owns the socket, ciphertext flows between the two, OpenSSL never sees an fd. Includes an embedded Mozilla CA bundle (no runtime file lookup), SNI, hostname verification, TLS 1.2 floor, ALPN, handshake timeouts, and a per-server handshake rate limiter. uWS's TLS path uses the same vendored OpenSSL build. |
| **PCRE2** | 10.49 | BSD-3-Clause | The `RegExp` backend and regex routing in the webserver. A repeatedly used `RegExp` prepares SLJIT code at its 32nd match attempt. The interpreter handles cold patterns and remains available as a fallback. |
| **libsodium** | 1.0.22 | ISC | `std/crypto`: `randomBytes`, `randomUUID` (v4), `sha256`/`sha512`, HMAC, `blake2b`, and the AES-256-GCM envelope (nonce ‖ ciphertext ‖ tag, base64; tampering throws a catchable `Thrown`). Also seeds the Map/Set bucket hash. |
| **xxHash** | v0.8.3 | BSD-2-Clause | `std/hash`'s `xxhash64`, and the XXH3 seed-based bucket hash behind `Map`/`Set` iteration and lookup. Non-cryptographic, chosen for raw throughput. |
| **ankerl::unordered_dense** | v5.3.3 | MIT | The `Map`/`Set`/`LRUCache`/`BitSet`/`MultiMap` backing store - dense open-addressing tables, header-only. `Queue` moved to the moodycamel concurrentqueue in the v0.2.6 change set; everything else on this row stays put. This gives CP3 maps higher performance than `std::unordered_map`. |
| **fast_float** | pinned `master` @ `6a3fabc3` | Apache-2.0 | JSON number parsing in `std/json`'s reader as it stands today. In the v0.2.6 change set the `std/json` parse backend is simdjson (row below), which owns the scanner and the number bytes; no other in-tree consumer exists (`std/env` and `std/url` never moved onto it). |
| **simdjson** | v5.1.1 | Apache-2.0 | The `std/json` **parse** backend in the v0.2.6 change set - `JSON.parse<T>`, `parseFile`/`parseFileSync`, the file-API read path, and the number/scanner. The engine decides the scanner cursor; the hand-written record/array builders consume it. Public API and diagnostics are unchanged. Vendored as a single amalgamated translation unit (`vendor/third_party/simdjson/include/simdjson.h` + `src/simdjson.cpp`) compiled into the consuming program - no archive. |
| **glaze** | v9.1.0 | MIT | The `std/json` **stringify** backend in the v0.2.6 change set - `JSON.stringify`, `stringifyToFile`/`stringifyToFileSync`. JSON serialization only; glaze's CSV/CBOR/BSON and every non-JSON serializer are explicitly excluded. Header-only (`vendor/third_party/glaze/include/glaze/`); templates instantiate on demand - nothing to link. Public API unchanged. |
| **simdutf** | v6.1.0 | Apache-2.0 / MIT | Validates UTF-8 for `TextDecoder.decode` in `std/text` and handles bulk Base64 conversions for the built-in `Buffer` type. |
| **oneTBB** | v2023.1.0 | Apache-2.0 | Schedules `parallel.for`, `parallel.reduce`, and `Array.parallelSort` work. The native build selects the static archive when generated code uses one of these backends. |
| **moodycamel concurrentqueue** | v1.0.4 | BSD-2-Clause | Re-backs `std/collections`' `Queue<T>` only, in the v0.2.6 change set - exact size semantics via atomic counters (not moodycamel's `size_approx`), with `peek()` served from a cached head slot. Every other collection keeps its current backing (unordered_dense, vectors, heaps). Header-only (`vendor/third_party/moodycamel/`). Public API unchanged. |
| **clang-c headers** | LLVM `llvmorg-23.1.0` | Apache-2.0 (LLVM exception) | Declare the C interface used by `cp3 native-install` to parse C and C++ headers. Full distributions load libclang from the bundled toolchain by default. |
| **Function2** | 4.2.5 | BSL-1.0 | Header-only callable storage for the copyable callbacks returned by `Promise.withResolvers()`. Each resolver stores its promise-state handle inline. |
| **zlib** | 1.4 | zlib | Streaming gzip and deflate for `std/network` response compression, and the gzip/deflate decoder for fetch responses. The encoders link when the generated program uses `compression()`; the decoder rides with fetch. |
| **Brotli** | 1.2.0 | MIT | Streaming Brotli encoder for `std/network` response compression, and the Brotli decoder for fetch responses. The encoder and common static libraries link with the same middleware; the decoder rides with fetch. |
| **Dragonbox** | 1.1.3 | BSL-1.0 | Supplies the shortest decimal significand and exponent for finite, nonzero `f32` and `f64` values. CP3 applies its existing JavaScript-compatible text rules. The pinned header and license live in `src/runtime/include/cp3/third_party/`. |
| **Rigtorp SPSCQueue** | 2.0.1 | MIT | Bounded ring for worker messages. Full rings spill to a FIFO under the port mutex so messages keep their order relative to errors and senders can continue queuing. |

## Libraries not in use

| Library | Pinned | Status | The reason |
| --- | --- | --- | --- |
| **llhttp / http-parser / nghttp** | — | Not vendored | Server-side HTTP parsing is uWS's built-in parser; fetch parsing is hand-written and self-contained. |
| **nlohmann/json, fmt, spdlog, Boost** | — | Not present | No comfort headers, no logging facade, no grab-bag — the runtime is exactly the surface above. |
| **mbedTLS / BoringSSL** | — | Rejected | OpenSSL's stable C ABI and uWS's native integration won; mbedTLS was the fallback if OpenSSL had failed to vendor. |

## Build integration

Every family with a native backend owns one row of build wiring in its own `native.hpp` (e.g. `src/std/network/codegen/native.hpp`): the include dirs, the defines, the runtime translation units to compile, the library directories, and the libraries to link — for example, `std/network` contributes `-DUWS_NO_ZLIB -DCP3_TLS_OPENSSL -DCP3_UWS_SSL`, compiles the marked runtime TUs, and links `uSockets`, `uv`, `ssl`/`crypto`, `sodium`, `xxhash`, and the platform sockets libraries on Windows.

In the v0.2.6 change set, the JSON, collections and parallel backends ride the same machinery:

- Header-only include-only libraries (unordered_dense, fast_float, moodycamel concurrentqueue, glaze) flow through the runtime mirror include roots the same way fast_float is consumed today - there is no archive to link, and their templates instantiate on demand in the consuming TUs. glaze's `glaze/csv` and every non-JSON serializer are not included anywhere.
- simdjson adds no archive either: its amalgamated `simdjson.cpp` is compiled as one additional translation unit into the consuming program.
- The `core/parallel` native row supplies the oneTBB include root and the `-ltbb` link line when generated code names `cp3/parallel/parallel.hpp` or `cp3/array_parallel_sort.hpp`. The Windows x64 archive lives at `vendor/third_party/oneTBB/lib/libtbb.a` and the Linux x64 archive at `vendor/third_party/oneTBB/lib/linux-x64/libtbb.a`. Worker message delivery uses its own backend.

The build selects rows **by your import graph** (plus a few content markers for core features like regex literals, the collections runtime, and `parallel.*`): a program that never imports `std/network` compiles and links **none** of the network backend, and no unused archive is pulled in. `--show-runtime` identifies exactly which TUs and headers a program was built against. Marker-gated selection means the cost table is the import table.

## Dependency rationale

Every dependency is code that is included in every user binary and every audit. CP3 therefore includes only the libraries that cannot practicably be replaced in-house — the TLS stack, the reactor, the cryptographic substrate, the regular-expression engine, the JSON scanner and serializer, and the parallel scheduler — and excludes every function that can be implemented in-house with less surface area. This minimizes the amount of in-house implementation code for security-critical functions: entire classes of vulnerabilities remain in code that CP3 did not write.

Three caveats apply: `fast_float` is pinned to a `master` commit rather than a tag, the vendored OpenSSL tree carries no `LICENSE` file of its own (Apache-2.0 is recorded in `VERSION.txt` and the manifest), and oneTBB is linked as a static archive even though upstream labels that configuration unsupported. All three are tracked in the vendoring manifest; none of them changes what a program links.

## Performance choices and open evaluations

- **Random-number generation.** `Math.random()` uses xoshiro256+ seeded through SplitMix64. `std/crypto` uses its own cryptographic randomness path.
- **Runtime links.** Core parallel kernels, regular expressions, and other native families bring in their backend when generated C++ uses them. HTTP compression encoders have the same on-use link policy.
- **Backend promotion.** PCRE2 moves eligible hot patterns to JIT code. Bulk Base64 has a SIMD path, while short inputs can use the scalar codec. Measure both sides when changing a threshold.
- **Open evaluations.** Compare the remaining library ideas against the backends already in use, including Unicode and hex operations, narrower typed JSON paths, and TLS or WebSocket workloads. [Library candidates](https://github.com/Krishnesh-Mishra/cp3/blob/master/ROADMAP.md#library-potential-audit-vendored-but-underused)

## Related pages

- [Async non-blocking I/O](./06-optimization-inventory/02-async-and-promises.md) — the loop these libraries ride on
- [Ownership and garbage collection](./06-optimization-inventory/03-ownership-and-garbage-collection.md) — lifetimes in the runtime these libraries inhabit
- [Compiler design](./01-compiler-design.md) — where the link step sits in the pipeline
- [Native interop](/package-management/03-native-libraries/) — the foreign-function boundary, for when you need one more library
