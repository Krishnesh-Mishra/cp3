---
title: "Network and file throughput"
---

The reactor schedules requests and socket readiness on their owning loop. These mechanisms reduce copies, connection setup and repeated allocation.

## Route dispatch

The base HTTP dispatcher skips mismatched methods before matching paths. For strict, case-sensitive literal routes it compares the original strings directly, keeping trailing slashes significant. A segment starting with `:` or `*` uses the segment matcher, which stores captures on the request. The dispatcher copies the matched handler before callbacks run so route registration during dispatch cannot invalidate it.

Single handlers registered as `(req, res)` skip allocation of the `next()` continuation and its progress flag. Middleware and handler lists retain the continuation. The request context holds the settings scope inline, keeping it alive across async continuations without a separate allocation.

### Synchronous response-only routes

For a string path and one synchronous arrow with two distinct plain parameters, `replyOnlyHandler` checks that the request is unused and the response appears only in direct writes. Simple local declarations and `status` or `header` calls may precede a final `text`, `send` or `json` call. Initializers and arguments may use literals, identifiers, member reads and calls independent of both parameters. Branches, nested closures, destructuring and unrecognized expressions keep ordinary dispatch.

`dispatchReply` checks only the leading sequence of eligible routes, in registration order. It compares the method and exact path without the query. A path containing `:` or `*`, a subrouter mounted with `use`, middleware or any other unmarked route ends the scan. Ordinary dispatch resumes at the first untried route. A match with `Content-Length` or `Transfer-Encoding` resumes at that same route. Configured apps and servers with an error handler skip the scan entirely.

On a direct match, the runtime skips the pending request, parsed request fields and settings scope. It copies the handler before invoking it on every request, so registering another route cannot invalidate the callback. The response retains HEAD handling, [completion accounting](#connection-reuse) and abort handling. A writable retry locks the weak reference set at response construction for the duration of the callback. An exception before the response is sent produces a 500.

`bindReply` captures only the shared response state in the abort listener, avoiding a copy of the public handle and its status string. An abort cancels writable retries, releases any retained bytes and finishes the request once.

For a response-only route with neither a body filter nor an explicit `Content-Type`, `startHead` writes the default type directly during the synchronous cork callback. Ordinary dispatch and filtered responses keep an owned default header. An explicit type always takes precedence, regardless of the header name's casing.

In `http-round-trip.cp3`, B15 and B16 check that the first registered handler produces fresh replies with status 201. B17 checks a POST with a body and B18 checks a handler that reads `request.path`. B20t checks the default text type alongside `X-Mode` and verifies that a lowercase `content-type` overrides the default without changing the body.

## HTTP request and response work

uWebSockets lowercases field names in place while parsing the request. The server copies those names into `req.headers` without a second lowercase pass. Repeated `Accept-Encoding` values still combine in arrival order.

With `trust proxy` set to `None`, the settings layer skips forwarded header lookups and uses the socket peer as the sole address in the chain. This avoids copying the header map on a lookup miss. Trusted proxy modes still resolve the address chain and protocol from the forwarded headers. The settings layer stores the resolved protocol once and reuses it for the internal header slot.

For requests with neither `Content-Length` nor `Transfer-Encoding`, the server tracks the empty body inline. It allocates the shared stream state and completion promise only when a reader needs them or the request is copied. Copies share the reader claim and end event. A reader started during dispatch waits for the parser's final empty chunk. A later reader sees the recorded completion or abort.

`HttpRequest::BodySlot::materialize` and `bodyStateHandle` live in `runtime_fetch.cpp`. WebSocket upgrade requests use the same lazy body state. A standalone WebSocket client already links this transport and can resolve the request copy operation without linking the HTTP server dispatcher.

Either framing header, including `Content-Length: 0`, selects the streaming path. The server creates the body state at headers time so chunks can arrive while the handler runs. The data and abort callbacks each capture only the pending request, which holds the shared body state. Chunk processing keeps the request alive through subscriber callbacks. An abort detaches the native response and wakes waiting readers with an error.

The server builds `req.originalUrl` by appending the query to the path only when present. It formats the peer address directly from socket bytes, writing IPv4 and IPv4-mapped IPv6 as dotted quads and preserving expanded IPv6 text. The default `200 OK` status uses a literal. Custom status messages and other codes still use the status formatter.

| Implemented | Scope |
| --- | --- |
| Child-process plumbing | Spawns run two reader threads per child (the exit wait folds into the stdout reader after EOF instead of a third waiter thread), chunk handlers take strings by const reference (by-value listeners copy exactly once at their boundary), and reader buffers are 64 KiB heap locals. |
| HTTP and WebSocket copies | Eligible HTTP response chunks borrow the payload. Fetch reuses receive storage for response bodies. WebSocket sends borrow bytes and can mask directly into frames. |
| HTTP response compression | `compression()` links streaming encoders when used. Responses negotiate encoding with the client. |
| Bulk synchronous file reads | Large `fs.readFileSync` reads use bulk I/O. Async file work is a separate scheduling question. |
| Fetch connection pooling | Plain-HTTP `fetch` reuses idle connections per origin from a bounded pool (64 idle per origin), retrying idempotent requests once on a stale pooled connection. Interleaved head-to-head runs place `http-client-concurrent` ahead of the JavaScript client on this host. |
| Accepted-socket `TCP_NODELAY` | Sockets accepted by the uWS server run with `TCP_NODELAY`, matching cp3's own socket paths. With Nagle on, a small header write followed by body chunks stalls behind the peer's delayed ACKs whenever the peer reads slowly; on `large-response` (1 MiB bodies) this was the difference between 479 req/s at 14.5 ms p95 and 1871 req/s at 1.3 ms p95. |

### Buffered responses under backpressure

For a non-chunked body, `sendBuffered` borrows the payload for the first `tryEnd`. If the socket accepts the whole body, the response keeps no copy. On a partial write, the response copies only the bytes after `getWriteOffset()` so the handler can release its original buffer.

On plain sockets, the vendored `uWebSockets/include/AsyncSocket.h` can submit the buffered headers and body together. Windows uses one synchronous `WSASend` with two spans on the nonblocking socket. Other platforms use `us_socket_write2`. This scatter/gather write requires a nonempty corked prefix, no outstanding buffered bytes and an optional body that exceeds the remaining cork space. Smaller writes still fit in the cork buffer. TLS, a combined length above `INT_MAX` or a write that makes no progress uses the ordinary uncork path.

On a short Windows send, the socket moves any unsent prefix to the start of the cork buffer and uncorks it with the original body. If the prefix went through, the socket clears the cork state and writes only the remaining body. Both paths return to uSockets for writable notifications and backpressure.

Only accepted body bytes advance the HTTP write offset. If the write stops inside the prefix, the socket queues the rest of the prefix and reports zero body bytes. Once the entire prefix is accepted, the socket subtracts its length from the accepted count. This keeps header retries separate from body retries.

uWebSockets reports each writable offset from the start of the original body. The retry subtracts the retained suffix's starting position (`totalSize - retainedBody.size()`) and passes a view of the remaining bytes to `tryEnd` with the original total size. This keeps the same allocation across retries. Completion or abort releases it. In `http-round-trip.cp3`, B19 checks status 200 and compares the entire received body against a repeating 23-byte pattern.

## Connection reuse

Each HTTP response stores its server reference and socket key directly. The first terminal write completion or abort takes the reference and calls `noteRequestFinished`. A reentrant callback cannot decrement the in-flight count twice. During graceful shutdown, the last completion schedules the close notification.

The HTTP server keeps one entry per tracked socket. Its count goes to zero when the last response finishes, so the next keep-alive request reuses the entry. The first request on a new entry enables `TCP_NODELAY`. Aborts remove the entry. A uWebSockets disconnect filter also removes idle entries when peers close after a successful response. `closeIdleConnections()` remains best effort and selects only zero-count entries.

Plain HTTP fetch pools idle connections by origin. Explicit connection-close requests and streaming uploads bypass the pool. A stale connection can be retried once for an idempotent request.

## Shared HTTP and WebSocket listener

`wss.mountHttp(app)` snapshots the HTTP routes and settings on a live WebSocket listener. The HTTP app must be unbound, open and free of TLS options. The WebSocket server owns the listener, TLS context and event-loop retain. A second mount fails. Routes added to the original app after mounting stay outside the snapshot.

The upgrade handler copies request fields and headers only for `verifyClient`, `handleProtocols` or a connection listener that receives the request. A snapshot survives until open only when the connection listener needs the request or a subprotocol was selected. The open handler moves it out of the socket before calling user code and transfers the protocol to the connection.

Text and binary messages use the connection reference in the socket's user data directly. Dispatch holds a local reference through the callback, so the handler can close its own socket. The server still tracks handles for the connection lifetime.

For messages, pings and pongs, the server borrows the frame bytes through listener selection. When both text and binary listeners are registered, the frame kind selects the listener. A single payload listener receives either kind. The runtime constructs only the selected string or buffer before invoking the callback. A listener that takes no payload needs neither.

All 66 network checks in groups B, C, D and Z passed, including B19. D6 checks text and binary echo, pong and close acknowledgement. D7 checks that the mounted route serves `200 ready` on the same port and a later route returns `404`. The fixture also checks duplicate mount rejection. Four execution cases passed under `network` covering `websocket-client-and-server`, `websocket-per-message-deflate`, `http-and-websocket-threads` and `secure-websocket-connection-error`.

## TCP socket ownership and timers

Only outbound sockets carry the DNS request, connect request and connect timeout storage in `TcpClientImpl`. Both accepted and outbound sockets allocate an idle timer only when `idleTimeout` is positive. Closing either timer with `uv_close` keeps its socket state alive until libuv releases the attached reference in the close callback.

The server stores each accepted `TcpSocket` in one table keyed by its implementation pointer. References to the stored handles survive rehashing. The socket retains its accepting server through the close callback, so `connectionCount()` still includes that peer while its listener runs. Server shutdown walks the table directly and schedules each close. The runtime removes the entry after the close listener returns.

The compiler emits by-value captures for `TcpSocket.on` listeners so each loop iteration keeps its own socket handle. Mutable bindings still share cells. After the last read or write callback, `emitClose` marks the socket closed and moves its listeners into local storage before invoking the close listener. This releases captures when the callback exits, even when a listener holds its own socket. Repeated closes and late listener registrations have no effect.

The `tcp-timer-close` fixture checks eight clients with connect and idle timeouts enabled. Each client receives a reply, each side observes one close per connection and the server still counts the closing peer during its callback.

## Local database client patches

These changes live in local copies of the `postgres` 0.4.1 and `redis` 0.3.1 packages. They ship separately from the CP3 compiler.

When the PostgreSQL pool is full, a release hands the connection directly to the oldest waiting caller. Only callers with a positive `connectionTimeoutMillis` arm a timer. Release and timeout both remove the claim before resolving it, so only one can settle the wait.

On established PostgreSQL sockets, statement preparation and queries without a statement timeout use `io.pollUntilDone` to resume on socket readiness. Pending or refused connections retain timer polling because the reactor can miss those wakeups. Queries with a statement timeout retain the cancellation watchdog.

The Redis client advances an offset through complete RESP frames in a receive buffer and slices off the consumed prefix once per batch. A partial frame stays buffered for the next read. A standalone RESP3 client can share its command socket with subscriptions when isolation is disabled. Pools, RESP2 clients and clients requesting isolation route subscriptions through a dedicated subscriber outside round-robin command dispatch.

## Read and write buffers

Plain HTTP request heads and bodies can be submitted as a two-buffer write, avoiding a body copy. Seekable synchronous file reads fill the size-probed allocation directly. If more bytes are allowed, a one-byte EOF probe avoids a speculative 256 KiB scratch allocation. Growing files and virtual files reporting zero size still drain up to the requested limit, and read errors remain errors. Non-seekable inputs retain streaming reads. Synchronous writes consume caller views directly where supported.

## Synchronous process output

`process.stdout` and `process.stderr` share C stdio with console output. In `src/std/process/runtime_output.cpp`, `write` passes a string or Buffer view and its byte count to `fwrite`, then flushes. Embedded NUL bytes survive and no newline is added. `writev` writes the views in order and flushes the destination once at the end. These operations alone no longer pull in C++ iostream formatting.

The runtime flushes stdout before writing to stderr. `process.exit(code)` flushes all open C output streams before exit. The CLI case `sync-process-binary-stdio.json` checks exact stdout and stderr contents across a binary write, a two-buffer `writev`, an explicit flush and text writes.

## Standard input delivery

The ordinary `process.stdin` reader appends bytes to one string. A pending event-loop task covers all bytes and EOF recorded before the task takes the lock. It clears the pending flag under that lock so later arrivals can schedule another delivery. Promises settle and listeners run after the lock is released.

`readLine()` requests consume lines in order. Line listeners share a separate cursor, starting at the next unread line when the first listener registers. Each `LineCursor` records the line start and the offset already searched. An unfinished line needs only its new bytes scanned on the next pass. The cursor strips a trailing carriage return, preserves blank lines and delivers a final unterminated line at EOF.

The ordinary reader retains the full input for `readAll()`. It splits the whole input into an array only for `readLines()`. This saves the eager queue of line strings while memory for the original bytes still grows with input size.

Raw `read()` and `readInto(buffer)` share a separate byte cursor. The former copies available bytes directly into the result `Buffer`. The latter fills up to the destination length and leaves the remainder for the next read. Once the bytes run out at EOF, the results are an empty buffer and zero respectively. Mixing raw and line reads remains unsupported.

`drainRawReads` keeps the first completion record on the stack. Only additional completions in the same pass need vector storage. The loop settles promises in request order after releasing the lock. The ordinary reader still retains the input history.

### Raw reads from regular files

When the only stdin operations across all units are `read()` and `readInto()`, the generated entry point can call `enableRawFileInput()`. A line or whole-input read, listener, `close()` or `setRawMode()` selects the ordinary reader. The compiler also excludes programs using readline, workers, parallel execution, networking or native headers. The single-module emitter excludes scale mode. The runtime checks the input descriptor before the first read. Pipes, terminals and failed checks keep the ordinary reader.

The file reader keeps one current block and at most one prefetched block of 64 KiB each. It recycles storage once the byte cursor reaches the end of a block. This bound covers reader storage. The caller can still retain returned buffers. The loop thread fills user buffers and settles requests in order. Only a request waiting for input keeps the loop alive.

Where `resize_and_overwrite` is available, `fread` fills the block without a preliminary zero fill. Other builds resize the block before reading and shrink it afterwards. Both paths expose only the bytes read, including a short final block.

If the prefetched block stays unread for a second, the reader thread exits and leaves the block available. A later read can consume it and restart the thread when more bytes are needed. Retirement and startup hold the same lock.

`tests/areas/cli/cases/commands/specifications/core/stdin-delivery.json` checks concurrent line requests, listener order, one close notification, whole-input reads, queued raw reads and short buffers at EOF. It also checks the generated entry point with raw reads alone and with `readAll()` in an imported unit.

Source: `src/std/network`, `src/std/fs` and `src/std/process/runtime.cpp`.
