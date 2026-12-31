---
title: "Network and cryptography"
---

## Event loop and HTTP

libuv 1.53.0 (MIT) handles I/O readiness, TCP, UDP, DNS and asynchronous file work. CP3's event loop coordinates callbacks with the per-thread libuv loop. The `std/os`, `std/process` and `std/readline` packages also use libuv. The file APIs in `std/json` can reach the same file runtime as `std/fs`. See [Async execution, workers and I/O](../06-optimization-inventory/10-async-and-io/index.md).

`createServer` uses uWebSockets and uSockets 20.80.0 (Apache-2.0) for HTTP/1.1 serving. uWebSockets parses requests and handles server-side WebSocket upgrades and frames. CP3 dispatches handlers and tracks socket lifetimes. A buffered response can borrow its body for the first write. On a partial write, CP3 retains the unsent suffix for retry.

`fetch` uses the client transport and CP3's response parser. The network package selects server, client and WebSocket source files separately. See `src/std/network/codegen/native.hpp` and [Network and files](../06-optimization-inventory/10-async-and-io/04-network-and-files.md).

## TLS and compression

OpenSSL 3.5.5 (Apache-2.0) supplies TLS. For the CP3 TLS transport, libuv owns the socket and passes ciphertext to OpenSSL through memory buffers. The transport supports an embedded Mozilla CA bundle, hostname verification, a TLS 1.2 minimum and handshake limits. A failed secure handshake does not retry as plaintext. The uWebSockets TLS server uses the same OpenSSL build through `SSLApp`.

zlib 1.4 (zlib license) handles gzip and deflate. Brotli 1.2.0 (MIT) handles Brotli streams. Fetch decodes compressed responses. The `compression()` middleware selects the HTTP response encoder source. The network package lists the compression archives even in builds that only use the client.

WebSocket per-message deflate uses zlib when negotiated. The network build includes the uWebSockets headers with compression enabled and links uSockets. The older `libuWebSockets.a` stub built with `UWS_NO_ZLIB` is unused. The `websocket-per-message-deflate` case covers the negotiated path.

## Randomness and cryptography

`std/crypto` uses libsodium 1.0.22 (ISC) for random bytes, UUID generation, SHA-256, SHA-512, HMAC, BLAKE2b and authenticated AES-256-GCM encryption. Decryption rejects tampering. The [collection seed path](./04-collections-and-sorting.md#bucket-hashes-and-checksums) can also use libsodium.

`Math.random()` uses thread-local xoshiro256+ state seeded through SplitMix64. See `src/std/math/include/cp3/std/math.hpp` and `src/std/crypto/runtime.cpp`.
