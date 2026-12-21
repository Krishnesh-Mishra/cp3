---
title: "Network and file throughput"
---

The reactor schedules requests and socket readiness on their owning loop. These mechanisms reduce copies, connection setup and repeated allocation.

## Route dispatch

The base HTTP dispatcher skips mismatched methods before copying handlers. It compares plain literal route paths directly and scans parameter and wildcard paths as borrowed string segments. Captures are still owned by the request. Matched handlers are copied before callbacks run so route registration during dispatch cannot invalidate the active handler.

| Implemented | Scope |
| --- | --- |
| Child-process plumbing | Spawns run two reader threads per child (the exit wait folds into the stdout reader after EOF instead of a third waiter thread), chunk handlers take strings by const reference (by-value listeners copy exactly once at their boundary), and reader buffers are 64 KiB heap locals. |
| HTTP and WebSocket copies | Eligible HTTP response chunks borrow the payload. Fetch reuses receive storage for response bodies. WebSocket sends borrow bytes and can mask directly into frames. |
| HTTP response compression | `compression()` links streaming encoders when used. Responses negotiate encoding with the client. |
| Bulk synchronous file reads | Large `fs.readFileSync` reads use bulk I/O. Async file work is a separate scheduling question. |
| Fetch connection pooling | Plain-HTTP `fetch` reuses idle connections per origin from a bounded pool (64 idle per origin), retrying idempotent requests once on a stale pooled connection. Interleaved head-to-head runs place `http-client-concurrent` ahead of the JavaScript client on this host. |
| Accepted-socket `TCP_NODELAY` | Sockets accepted by the uWS server run with `TCP_NODELAY`, matching cp3's own socket paths. With Nagle on, a small header write followed by body chunks stalls behind the peer's delayed ACKs whenever the peer reads slowly; on `large-response` (1 MiB bodies) this was the difference between 479 req/s at 14.5 ms p95 and 1871 req/s at 1.3 ms p95. |

## Connection reuse

Plain HTTP fetch pools idle connections by origin. Explicit connection-close requests and streaming uploads bypass the pool. A stale connection can be retried once for an idempotent request.

## Read and write buffers

Plain HTTP request heads and bodies can be submitted as a two-buffer write, avoiding a body copy. Seekable synchronous file reads fill the size-probed allocation directly. If more bytes are allowed, a one-byte EOF probe avoids a speculative 256 KiB scratch allocation. Growing files and virtual files reporting zero size still drain up to the requested limit, and read errors remain errors. Non-seekable inputs retain streaming reads. Synchronous writes consume caller views directly where supported.

Source: `src/std/network`, `src/std/fs` and `src/std/process`.
