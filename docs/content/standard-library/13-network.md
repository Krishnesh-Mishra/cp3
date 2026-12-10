---
title: Networking
---
`std/network` exports `fetch`, `WebSocket`, `WebSocketServer`, `createServer`, `lookup`, `tls`, `Headers`, `Request`, `Response`, `FormData`, `AbortSignal`, `Router`, `static`, `cors`, `bodyLimit`, `cookieParser`, and `compression` as named imports:

```ts
import { fetch, WebSocket, WebSocketServer, createServer, lookup, tls, Headers, Request, Response, FormData, AbortSignal, Router, static, cors, bodyLimit, cookieParser, compression } from "std/network";
```

Network APIs are asynchronous and depend on DNS, remote hosts, ports, and operating-system resources. Handle rejection and close resources when finished.

Raw socket bindings (`createTcpServer`, `connectTcp`, `TcpSocket`, `TcpServer`, `createUdpSocket`, `UdpSocket`, `connectTls`, `createTlsServer`, `TlsSocket`, `TlsServer`) are exported since v0.2.1 - see [Raw sockets (TCP, UDP, TLS)](#raw-sockets-tcp-udp-tls) below.

## Fetch

`fetch(url, init?)` sends an HTTP request and resolves to a response object. Both `http://` and `https://` URLs are supported; HTTPS uses the same TLS engine as `connectTls` / `createTlsServer`, with certificate verification on by default (see **TLS trust and certificates** below). The optional initialization object supports `method`, `headers` (`Map<string, string>`), `body`, and `timeout` in milliseconds.

```ts
const response = await fetch("https://127.0.0.1:8080/health");
if (!response.ok) {
  throw new Error("health endpoint returned an error");
}
const text = await response.text();
```

`FetchResponse` exposes `ok`, `status`, `statusText`, and `headers`. Its body is buffered before `fetch` resolves. `text()` returns a promise for the text body, `arrayBuffer()` returns a promise for a Buffer, and `json<T>()` parses supported scalar or reified interface shapes. A failed HTTP status still resolves to a response; check `ok` or `status`. DNS, connection, timeout, unsupported-scheme, certificate-verification, and protocol failures reject the promise.

## TLS trust and certificates

`fetch` over `https://`, `new WebSocket("wss://...")`, and TLS servers all verify peers by default: the server certificate chain is checked against the Mozilla CA bundle embedded in the binary, the hostname is matched against SNI (the URL host), and the protocol floor is TLS1.2. There is no runtime filesystem dependency for public CAs.

- **Operator override**: set `SSL_CERT_FILE=/path/to/bundle.pem` before launching the process to replace the embedded bundle with your own (for a corporate or private PKI). The override file must exist and parse; if it does not load, verification falls back to the embedded bundle.
- **Server options**: `createServer({ tls })` and `new WebSocketServer({ port, path?, tls })` take PEM **file paths** only (`cert` and `key`) — inline PEM strings are rejected with `ERR_TLS_INVALID_OPTIONS`. `ca` (a client-certificate CA list for mTLS) and file passphrases are accepted as `passphrase` on an encrypted `key`.
- **`minProtocol`**: `"TLSv1.2"` (default) or `"TLSv1.3"`. Lower floors are refused with `ERR_TLS_INVALID_OPTIONS`.
- **Fail closed**: a TLS misconfiguration (missing/unreadable cert/key, unloadable CA) throws `ERR_TLS_INVALID_OPTIONS` synchronously at server construction; a verification failure during the handshake surfaces as a `TLSError` with `[CODE] message` (e.g. `[CERT_UNTRUSTED] ...`, `[ERR_TLS_HANDSHAKE_TIMEOUT] ...`) as the promise rejection. On a build without a TLS backend, TLS entry points fail with `ERR_TLS_BACKEND_UNAVAILABLE` instead of silently degrading to plaintext. The ARM64 packages are built with OpenSSL but have not been run on ARM64 hardware.

## `tls()` — reusable TLS options

`tls` is a named import usable as a factory: `tls({ cert, key, ... })` evaluates to a reusable options object, which can be passed to `createServer({ tls })` or `new WebSocketServer({ port, tls })`:

```ts
import { tls, createServer } from "std/network";

const creds = tls({ cert: "cert.pem", key: "key.pem", minProtocol: "TLSv1.2" });
const app = createServer({ tls: creds, bodyLimit: 1 << 20 });

app.get("/health", (req, res): undefined => res.text("ok"));
app.listen(443, () => console.log("listening on https://0.0.0.0:443"));
```

The same object can also be inlined directly in the options literal: `createServer({ tls: { cert: "cert.pem", key: "key.pem" } })`. `tls: true` still means "TLS enabled with default options" and requires `cert`/`key` at runtime.

Numeric network values follow the project mode. A `typescript` package keeps `number`; a `native` package uses the exact standard-library width: `status` and ports (including `address().port`) are `u16`, the server option `threads` (1..64) is `u8`, and body/byte counts are `usize`/`u64`. `res.status` and `listen(port)` never pass through a floating-point value in native mode.

A timeout of zero means no timeout. A request that never settles remains pending and keeps event-loop work alive. Use a positive timeout for operations that need a deadline. Headers are represented by a CP3 Map, and the implementation owns framing headers such as host and content length.

## WebSocket client

`new WebSocket(url, protocols?, options?)` creates a client connection over `ws://` or `wss://`. The optional second argument offers subprotocols — a single name (`"chat"`) or a list (`["chat", "super"]`); the negotiated protocol is then readable on the socket. Over `wss://`, the server certificate is verified exactly like `https://` (embedded Mozilla CA, SNI, TLS1.2 floor, `SSL_CERT_FILE` override).

The optional third argument is a Node `ws`-style options object:

| Option | Default | Meaning |
| --- | --- | --- |
| `headers` | — | Extra handshake headers: a `Map<string, string>` or a `Headers` value. Framing-owned names are skipped case-insensitively (`Host`, `Connection`, `Upgrade`, any `Sec-WebSocket-*`); lines containing CR/LF are dropped. |
| `origin` | — | Sends one `Origin: <value>` handshake header. |
| `maxPayload` | `16 MiB` | Maximum inbound frame size in bytes (`0` = the default). A larger frame fails the connection (error, then close `1006`). |
| `handshakeTimeout` | `0` (none) | Milliseconds to complete the handshake; on expiry the client fails with `std/network: WebSocket handshake timed out` (error, then close `1006`) and never opens. |
| `perMessageDeflate` | — | `permessage-deflate` offer: `true`, or `{ enabled?, level?, threshold?, clientNoContextTakeover?, serverNoContextTakeover?, serverMaxWindowBits?, concurrencyLimit? }` (see the server mapping table below). |
| `skipUTF8Validation` | `false` | Accepted for Node parity; a no-op here (the client does not validate UTF-8, and a uWS server always validates text frames). |

Client compression deviation: when the extension is negotiated the client still sends **uncompressed** frames (RFC 6455 allows a sender to leave frames uncompressed even after negotiation) and does not inflate compressed frames from non-cp3 peers. The vendored uWS build compiles with `UWS_NO_ZLIB`, so its server-side deflate/inflate streams pass bytes through unchanged while still negotiating the extension — a cp3 server's compressed-flagged frames therefore arrive intact at a cp3 client.

```ts
const socket = new WebSocket("wss://127.0.0.1:9000/events", ["chat"]);
socket.on("open", (): undefined => socket.send("hello"));
```

Wait for the `"open"` event before sending application messages: `send`, `ping`, and `pong` called while the socket is not OPEN **throw** (catchable in-program). There is one handler slot per event, so registering a later listener for the same event replaces the previous listener. An open socket keeps event-loop work alive — close it when the exchange is complete.

### Properties and constants

| Member | Type | Meaning |
| --- | --- | --- |
| `readyState` | `number` | `0` CONNECTING, `1` OPEN, `2` CLOSING, `3` CLOSED. A `close()` call moves the socket to CLOSING synchronously. |
| `url` | `string` | The constructor URL. |
| `protocol` | `string` | The negotiated subprotocol, or `""` when none was negotiated. |
| `extensions` | `string` | The negotiated `Sec-WebSocket-Extensions` value (for example `"permessage-deflate; client_no_context_takeover; server_no_context_takeover"`), or `""` when none was negotiated. Client-side only; always `""` on a server-accepted socket. |
| `bufferedAmount` | `number` | Payload bytes handed to `send`/`ping`/`pong` that have not been written out yet. |
| `CONNECTING` / `OPEN` / `CLOSING` / `CLOSED` | `number` | Ready-state constants `0`/`1`/`2`/`3`, readable both on the instance (`ws.OPEN`) and as statics (`WebSocket.OPEN`). |

### Methods

| Method | Meaning |
| --- | --- |
| `send(data: string \| Buffer)` | Sends a text frame (string) or binary frame (Buffer). Throws before OPEN. |
| `ping(data?: string \| Buffer)` | Sends a ping control frame; the peer answers with a pong automatically. Payloads over 123 bytes throw. Throws before OPEN. |
| `pong(data?: string \| Buffer)` | Sends a pong control frame (manual reply). Payloads over 123 bytes throw. Throws before OPEN. |
| `close(code?, reason?)` | Starts the closing handshake (defaults: code `1000`, empty reason) and moves `readyState` to CLOSING immediately. On a still-CONNECTING socket it aborts the connection attempt instead (the close event then reports `1006`). |
| `terminate()` | Drops the transport immediately, with no close frame; the peer observes an abnormal closure (`1006`). |

### Events (`ws.on(event, handler)`)

- `"open"` — the handshake completed; the socket is OPEN and may send.
- `"message"` — a data frame arrived. The payload reaches the handler as a `string` for text frames and as a `Buffer` for binary frames, selected by the handler parameter shape (untyped/`string` parameter → text slot; `Buffer` parameter → binary slot).
- `"ping"` / `"pong"` — a ping/pong control frame arrived (payload delivered like `"message"`). Ping frames are still answered automatically: the client sends a pong with the same payload right after the handler runs, so registering a `"ping"` handler only observes, never duplicates, the reply.
- `"close"` — `(code, reason)`; `1006` means the connection dropped without a close frame (transport failure, `terminate()`, or abort before open).
- `"error"` — a transport or handshake failure. An error is followed by `"close"` with `1006`.
- `"unexpected-response"` — `(statusCode, statusText)`; the handshake was answered with a non-101 status (for example a plain HTTP server, or a `verifyClient` refusal). It fires before `"error"`/`"close"`.

## WebSocket server

`new WebSocketServer({ port, path?, tls?, host?, protocols?, maxPayload?, perMessageDeflate?, verifyClient?, handleProtocols?, backlog?, clientTracking? })` binds a WebSocket listener:

| Option | Default | Meaning |
| --- | --- | --- |
| `port` | — | Listening port (required). |
| `path` | `"*"` | Route path for upgrades. |
| `tls` | — | Enables TLS for accepted connections (inline options or a `tls({...})` value; `cert`/`key` are PEM **file paths**). Without `tls`, the server is plain `ws://`. |
| `host` | all interfaces | Bind address (IP literal or hostname). |
| `protocols` | — (none) | Subprotocol allow-list (`string[]`). Negotiation picks the first **client-offered** protocol present in this list; with no list, the client's first offered protocol wins; with no overlap (or nothing offered) no subprotocol is negotiated (`protocol` stays `""`). |
| `maxPayload` | `16 MiB` | Maximum inbound message size in bytes. A larger message is never delivered to the message handler; the connection is closed instead. |
| `perMessageDeflate` | — (disabled) | `true`, or `{ enabled?, level?, threshold?, clientNoContextTakeover?, serverNoContextTakeover?, serverMaxWindowBits?, concurrencyLimit? }`. See the mapping table below. |
| `verifyClient` | — (accept all) | `(info) => boolean` upgrade gate. `info` is `{ origin, secure, req }` — the `Origin` header value (`""` when absent), whether the upgrade arrived over TLS, and the captured upgrade request. Returning `false` (or throwing) answers `401 Unauthorized` and never upgrades; the client sees an error/close `1006`. |
| `handleProtocols` | — (allow-list logic) | `(protocols, req) => string` subprotocol picker: receives the client-offered list and the upgrade request, and returns the chosen protocol (`""` = none), overriding the `protocols` allow-list negotiation. |
| `backlog` | — | Accepted for Node parity and **ignored**: this uWS version's listen options take libusockets flags, not a listen backlog, and no overload accepts one. |
| `clientTracking` | `true` | When `false`, `clients()` always returns an empty array; connection routing (message/close delivery) is unaffected. |

```ts
const wss = new WebSocketServer({ port: 9000, protocols: ["chat"], tls: { cert: "cert.pem", key: "key.pem" } });
wss.on("connection", (ws): undefined => { ws.on("message", (msg) => ws.send("echo")); });
```

Register a `"connection"` handler that receives the accepted socket and, optionally, the HTTP upgrade request. The request is populated from the handshake:

- `method` / `path` / `originalUrl` — request method, URL path (query string excluded), and the full URL including the query string.
- `query` — `Map<string, string>` of query parameters.
- `headers` — `Map<string, string>` of request headers (names lower-cased, e.g. `sec-websocket-version`).
- `cookies` — `Map<string, string>` parsed from the `Cookie` header, when one was sent.
- `ip` — the client's remote address.
- `protocol` — `"ws"` (or `"wss"` over TLS).

The server handle itself supports `close()` (stop listening and drop connections), `clients()` (the currently connected WebSocket handles, as an array — iterate it to broadcast to every live socket), and `port()` (the bound port, which resolves the requested port once listening).

Server events: besides `"connection"`, `wss.on("listening", () => …)` fires once the listener is bound and `wss.on("error", (message) => …)` fires when the listen fails. Binding is synchronous during construction, so a handler registered right after `new WebSocketServer(...)` is delivered to immediately at registration; a listen failure with no `"error"` handler ever registered instead throws from `port()`/`clients()`.

`perMessageDeflate` sub-option mapping (the vendored uWS `behavior.compression` is a `CompressOptions` bit enum of compressor/decompressor window sizes — there is no options struct):

| Sub-option | Effect |
| --- | --- |
| `enabled` (or the boolean form) | Negotiates `permessage-deflate` with offering clients. Off/absent: compression disabled. |
| `clientNoContextTakeover` / `serverNoContextTakeover` / `concurrencyLimit > 0` | Selects dedicated per-socket compressor+decompressor streams instead of the shared pair. The numeric `concurrencyLimit` value itself is not enforced. |
| `serverMaxWindowBits` | In dedicated mode only, `9`–`15` picks the dedicated compressor window (`3KB`…`256KB`); `0`/out of range keeps the `256KB` default. Ignored in shared mode. |
| `level`, `threshold` | No uWS counterpart — accepted and ignored (the vendored streams always deflate at the zlib default level with no size threshold; and with `UWS_NO_ZLIB` the mock streams negotiate the extension but pass bytes through). |

Deviations from Node `ws` on this surface: `send(data, options)` compression hints and send callbacks are not offered; `skipUTF8Validation` is a no-op (above); client frames are never compressed (above); and `backlog` is ignored (above).

Each accepted connection is a full WebSocket handle with the same properties, constants, methods (`send`, `ping`, `pong`, `close`, `terminate`), and events (`"open"`, `"message"`, `"ping"`, `"pong"`, `"close"`, `"error"`) as the client, including the negotiated subprotocol on `ws.protocol`. Ping frames from a client are auto-ponged before the `"ping"` handler runs. Call `close()` on the server during shutdown.

## HTTP server with `createServer`

`createServer(options?)` constructs an HTTP server with route registration and middleware support. The options object supports `threads`, an integer of at least one, and the full config surface: `tls` — either a boolean (`true` enables TLS with default options and requires `cert`/`key` at runtime), an inline options object, or a value from the `tls({...})` factory — `cors` (`{ origin?, methods?, headers?, credentials?, maxAge? }`), `static` (a directory path), `bodyLimit` (maximum request-body bytes), `trustProxy` (honors `X-Forwarded-Proto`), `views` (a template directory for `res.render`), and `onError` (`(err, req, res) => ...`). An empty options object is valid. Each route handler can be synchronous or return `Promise<undefined>`. Routes and middleware execute in registration order. Calling `next()` from middleware continues the chain; it returns `Promise<undefined>`, so async middleware may use `await next()`. A chain that completes without sending a response returns 404. Requests over `bodyLimit` are rejected with 413 before the handler runs; CORS preflights are answered by the cors middleware alone.

With `tls`, `listen` serves HTTPS; the cert/key are PEM **file paths** read when the server is constructed (an unreadable or non-PEM file fails construction). `tls: true` with no cert/key throws `ERR_TLS_INVALID_OPTIONS` rather than serving plaintext.

```ts
const server = createServer();
server.get("/health", (request, response): undefined => {
  response.status(200).header("content-type", "text/plain");
  response.text("ok");
});
server.listen(8080, (): undefined => console.log("ready"));
```

The server supports `get`, `post`, `put`, `delete`, `patch`, `head`, `options`, `any`, and `use`. `listen(port, callback?)` begins accepting requests; `close()` shuts down the listener and connections. Request values include method, path, route `params`, query Map, headers Map, `cookies` Map, `ip`, and `protocol` (`http` unless `trustProxy` sees `X-Forwarded-Proto`). Request bodies are buffered before dispatch; `text()` and `json<T>()` read that body. The `port` and status-code parameters are `number` in a `typescript` package and `u16` in a `native` package, matching the values returned by `res.status`.

Responses support chainable `status(code)` and `header(name, value)`, `cookie(name, value, { maxAge?, path?, domain?, secure?, httpOnly?, signed?, sameSite? }?)` (`maxAge` is in seconds), `redirect(url, status?)`, `sendFile(path)`, and `render(view)` (serves from the configured `views` directory), plus terminal `text`, `json`, and `send` operations. `write(string | Buffer)` and `end()` provide chunked response writes. The first terminal response operation wins; code that tries to send a second response does not start a new response.

### Express completion (server surface)

A `createServer()` app and a `webserver()` app now share one settings surface: `app.engine(ext, fn)`, `app.locals`, `app.settings`, `app.render(view, options?)`, one-argument `app.get(name)`, `app.set(name, value)`, and `app.enable`/`disable`/`enabled` all work on both, and `res.render`/`res.locals`/`req.protocol` resolve through the same per-request scope (trust proxy included). Setting values are scalars (string, number, boolean, null, string array); function-valued settings are not supported. `"trust proxy"` accepts a boolean, a hop count, the named ranges (`loopback`, `linklocal`, `uniquelocal`, `trust all`), a single CIDR string (`"10.0.0.0/8"`), or a CIDR list (`["10.0.0.0/8", "192.168.0.0/16"]`): the forwarded chain is walked from the socket and the client is the first untrusted hop.

`res.send(payload?)` dispatches on the payload: a string answers `text/html`, a `Buffer` answers `application/octet-stream`, an object/array (or other value) answers JSON, another scalar answers JSON, and a number keeps the pinned cp3 meaning — that status with an empty body (this deviates from Express, whose `res.send(200)` bodies `"OK"`; cp3 fixtures pin the empty form). `res.sendStatus(code)` sends the status with its reason phrase as the body. `res.jsonp(payload, status?)` answers `callback(<json>);` as `text/javascript` when the query carries `callback`, else plain JSON. `res.statusMessage` is a writable string: when set, it replaces the default reason phrase on the status line.

Request helpers: `req.get(name)` / `req.header(name)` (the header value or `""`), `req.host` (alias of `hostname`), `req.ips` (the trust-proxy-resolved chain, client first; without trust proxy just `[req.ip]`), `req.url` (`baseUrl + path + query string`), `req.route` (the matched pattern, e.g. `"/users/:id"`), `req.app` (the handling server; without a bound server a fresh default one), and `req.range(size)` (parsed `Range` header entries with numeric `start`/`end`, clamped to `size`; missing/invalid yields `[]`).

Listening and discovery: `app.listen(port, host?, callback?)` and `app.listen(port, host, backlog, callback?)` (backlog is accepted for Express parity; the vendored uWS listen API has no backlog knob). `app.addressPort()` returns the bound port (port `0` binds an ephemeral one). `app.on("listening", cb)` fires on a successful bind; `app.on("error", cb)` receives the failure text instead of a throw (without it, a failed bind still throws).

Paths and handlers: verb first arguments accept `string | string[]` (array paths register once per element), and handler arrays (`app.get(path, [h1, h2])`) run in order on every app/router receiver. Sub-apps mount with `app.use(prefix, subApp)` / `app.use(subApp)`: the sub-app's routes registered **at mount time** are copied into the parent with the prefix prepended (a deviation from Express live mounting), and `subApp.mountpath` / `subApp.path()` report the prefix (inside a handler, `req.app.path()` does). Mounting a `webserver()` routing app as a sub-app is not supported; mount a `createServer()` app.

Route patterns additionally support `:name?` optional parameters (may be absent), `*name` named wildcards (`req.params` gains the named entry), and `:name(regex)` constrained segments (the segment must fully match, e.g. `:id(\d+)`) on both the server dispatcher and `Router`.

## Router and middleware helpers

`new Router(options?)` builds a mountable route set with the same `get`/`post`/`put`/`delete`/`patch`/`head`/`options`/`all` methods, plus `use`/middleware, `route(path)` chains, and nested routers. Mount with `app.use("/prefix", router)`; params, cases where `strict` or `caseSensitive` constrain matching, and custom path patterns (`:name`, `*`) follow Express-style semantics. `static(dir)` serves files, `cors(options)` answers `OPTIONS` preflights and stamps CORS headers, `bodyLimit(n)` rejects oversize bodies with 413, and `cookieParser()` fills `req.cookies`.

Use editor completion for the available route and middleware callback signatures.

## Response compression

Import `compression` from `std/network`. Install it before the routes or static middleware that send the response.

```ts
import { createServer, compression } from "std/network";

const app = createServer();
app.use(compression({ threshold: "1kb", level: 1 }));
app.get("/", (req, res): undefined => {
  res.text("A response worth compressing.\n".repeat(80));
});
app.listen(8080);
```

`curl --compressed -i http://localhost:8080/` asks the server for an encoding and decodes the body on receipt. CP3 reads `Accept-Encoding` and its quality weights. When supported codings tie, it prefers Brotli (`br`), then `gzip`, then `deflate`. It preserves `Vary` and adds `Accept-Encoding` where the representation can vary.

Pass the following options in a `compression({...})` object literal.

| Option | Default | Behavior |
| --- | --- | --- |
| `threshold` | `"1kb"` | Minimum known body size. Use a byte count or a binary-unit size string such as `"4kb"` or `"1.5mb"`. An unknown-length stream can start compressing with its first write. |
| `level` | `-1` | zlib's default setting. Use `0` through `9` to tune gzip/deflate. Level `1` favors speed. |
| `chunkSize` | `16384` | Encoder output buffer size in bytes, with a minimum of 64 bytes. |
| `memLevel` | `8` | zlib memory level from `1` to `9`. |
| `strategy` | `0` | zlib strategy from `0` to `4`. |
| `windowBits` | `15` | zlib window size from `8` to `15`. |
| `enforceEncoding` | `"identity"` | Encoding to use when the client omits `Accept-Encoding`. Values are `"identity"`, `"gzip"`, `"deflate"`, or `"br"`. |
| `filter` | Content-type check | A synchronous `(req, res) => boolean` predicate called when response headers are ready. It replaces the default MIME-type check. |
| `brotli` | Quality 4 | Encoder settings such as `{ params: { 1: 4 } }`. The numeric keys are [Brotli encoder parameters](https://github.com/google/brotli/blob/v1.2.0/c/include/brotli/encode.h). Key `1` sets quality. |

The default filter selects common compressible types such as text, JSON, JavaScript, XML, and SVG. Responses with `Cache-Control: no-transform`, an existing non-identity content encoding, or a partial range stay unchanged. Responses to `HEAD` and bodyless statuses have no compressed body. A strong `ETag` becomes weak if the middleware transforms the representation.

For streams, set `Content-Type` before the first `res.write()`. Call `res.flush()` after a message that clients need immediately, such as an SSE event. Call `res.end()` to finish the compressed stream. Frequent flushes can increase the number of transmitted bytes. The encoder runs on the server's request loop, so test the compression level with your typical response sizes and concurrency.

## DNS (`lookup`)

`import { lookup } from "std/network"` resolves a hostname to the **first** address it finds:

```ts
const address = await lookup("example.com");   // e.g. "93.184.216.34"
```

- Signature: `lookup(hostname: string): Promise<string>`. Takes exactly one argument; extra arguments are a compile-time error.
- Resolution goes through libuv `getaddrinfo` (the same path `fetch` uses). The first result is returned; there is no `lookupAll`, no options object, and no callback form.
- Rejects with an `Error` whose message names the hostname when resolution fails.
- The namespace spellings `network.lookup(hostname)` and `dns.lookup(hostname)` (via the default import `import network from "std/network"` / `import dns from "std/network"`) lower to the same runtime, but the named import `import { lookup } from "std/network"` is the documented form.

## Raw sockets (TCP, UDP, TLS)

Available since v0.2.1. The `std/network` registry exports the names in this section; programs that never use them link nothing extra.

### TCP — `createTcpServer` / `connectTcp` / `TcpSocket`

Named import: `import { createTcpServer, connectTcp, TcpSocket, TcpServer } from "std/network"`.

```ts
import { createTcpServer, connectTcp } from "std/network";

const server = createTcpServer({ threads: 4, maxConnections: 1000, idleTimeout: 30000, maxWriteBuffer: 65536 });
server.on("connection", (socket) => {
  socket.on("data", (chunk) => {              // chunk: string | Buffer (raw bytes, no framing)
    if (!socket.write(chunk)) {               // false = queued bytes reached maxWriteBuffer
      socket.on("drain", () => { /* resume writing */ });
    }
  });
  socket.on("end", () => socket.end());       // peer sent EOF (FIN)
  socket.on("error", (err) => console.log(err.message));
  socket.pause();                             // stop "data" delivery ...
  socket.resume();                            // ... and restart it
});
server.on("error", (err) => console.log(err.message));
server.listen(8080, () => console.log("listening"));

const client = connectTcp({ host: "127.0.0.1", port: 8080, timeout: 5000 });  // default 10000 ms
client.on("connect", () => client.write("hello"));
client.on("data", (chunk) => console.log(chunk));
client.on("error", (err) => console.log(err.message));   // e.g. "ECONNREFUSED: ...", "ETIMEDOUT: ..."
client.on("close", () => {});
```

**`createTcpServer(options?)`** — options (all optional; `number`s, integers):

| Option | Default | Meaning |
| --- | --- | --- |
| `threads` | `1` | Number of `SO_REUSEPORT` listener handles on the one shared loop. Does **not** create threads; every accepted socket runs on the same loop, so handlers are never concurrent. `1..64`; other values throw at construction. On Windows the fan-out collapses to one listener (the option is accepted, not an error). |
| `maxConnections` | `0` (unlimited) | Cap on live accepted sockets. Over-cap accepts are closed immediately — no `"connection"` event, no error; the peer sees a close/reset. |
| `idleTimeout` | `0` (disabled) | Milliseconds with no data in either direction before the socket is closed with an `ETIMEDOUT` error. Inactivity in both directions rearms the timer. |
| `maxWriteBuffer` | `65536` | High-water mark in bytes for `write()` back-pressure. `0` = unbounded (`write()` always returns true, `"drain"` never fires). |

**`TcpServer`**: `listen(port, callback?)` binds `0.0.0.0`; the host form binds an IPv4 literal — `listen(port, host, callback?)`. A bind failure (bad port, port in use, bad host) throws synchronously. Events: `"connection"` (a `TcpSocket`), `"listening"`, `"close"`, `"error"`. Also `close()` (closes listeners **and every live connection** immediately — there is no graceful drain), `listening()`, `addressPort()` (resolves `listen(0)`), `connectionCount()`. One handler per event; re-registering replaces.

**`TcpSocket`** (either side of the connection): `new TcpSocket(host, port, timeout?)` starts a client connect exactly like `connectTcp`. Events: `"data"` (chunk as `string` or `Buffer`), `"end"` (peer FIN), `"close"`, `"drain"`, `"connect"`, `"error"` (an `Error` object — `name` is `"Error"`, the Node-style machine code is a **message prefix**, not a property: `err.message` like `"ECONNREFUSED: connect ECONNREFUSED ..."`, `"ETIMEDOUT: connect timeout after N ms"`, `"EPIPE: ..."`; CP3 `Error` has no `.code`). Methods: `write(string | Buffer) -> boolean` (Node-style back-pressure: bytes are always queued unless the socket is closed/ended — then it returns `false` without queueing — and `false` means "queued bytes reached `maxWriteBuffer`, wait for `\"drain\"`"), `end([data])` (queue `data` if any, flush, then half-close with a FIN — the socket stays readable until the peer's EOF), `close()` (destroy immediately, queued bytes discarded), `pause()` / `resume()`, `isPaused()`, `isClosed()`, `isConnected()`, `bufferedBytes()`. Addresses: `remoteAddress()` / `localAddress()` (`"ip:port"` text, `""` when not connected), `remotePort()` / `localPort()`. Writes before `"connect"` are queued and flushed on connect, like Node.

**`connectTcp(options)`** — `connectTcp({ host, port, timeout?, idleTimeout?, maxWriteBuffer? })`, or the convenience `connectTcp(host, port, timeout?)`. **It is not a Promise**: the socket is returned immediately and outcomes arrive via `"connect"` / `"error"` / `"close"` (like Node's `net.createConnection`). `host` may be an IPv4 literal or a hostname (DNS via libuv, IPv4 only — IPv6 literals are rejected). `port` is required in practice; `0` is rejected. `timeout` defaults to `10000` ms; on expiry the socket emits `"error"` (`ETIMEDOUT`) then `"close"`. `timeout: 0` disables the connect timer (the OS TCP timeout applies).

Deliberate limits: IPv4 only for bind and connect; `"data"` chunks are raw TCP segments (libuv read sizes, up to 64 KiB) with **no framing** — the app must frame itself (length prefix, delimiter, ...); no TLS and no UDP on this path; server `close()` discards live connections and unflushed bytes.

### UDP — `createUdpSocket` / `UdpSocket`

Named import: `import { createUdpSocket } from "std/network"`.

```ts
import { createUdpSocket } from "std/network";

const socket = createUdpSocket("udp4");        // "udp4" | "udp6"
socket.on("message", (msg, from) => {          // msg: Buffer, from: { address, port, family }
  console.log("datagram from", from.address, from.port);
});
socket.bind(48244);                            // or socket.bind(port, "127.0.0.1")
socket.send("ping", 48244, "127.0.0.1");       // string (UTF-8) or Buffer
socket.close();
```

- `createUdpSocket(type)` — `type` must be `"udp4"` or `"udp6"`; anything else throws.
- `socket.bind(port)` binds the wildcard address of the family (`0.0.0.0` / `::`); `bind(port, address)` binds a **numeric IP literal** (no hostnames — there is no DNS on the UDP path); `bind(port, callback)` runs the callback once the port is bound (`"listening"` fires too). Port `0` requests an ephemeral port. Failure (bad port, address in use, already bound) throws synchronously.
- `socket.send(data, port, address)` sends one datagram to a numeric IP literal; the socket need not be bound first. Fire-and-forget: a **send-time** failure is reported via the `"error"` event, not thrown — but a bad port, unparseable address, or closed socket throws synchronously.
- `"message"` fires with the datagram as an owning `Buffer` and a `from = { address, port, family }` struct (`family` is `"IPv4"` | `"IPv6"`; `port` is `u16`, widened to `number` in a `typescript` package).
- Chunks larger than 64 KiB are truncated at the per-thread read buffer; there is no reassembly. One `thread_local` 64 KiB read buffer per thread receives every datagram (the delivered `Buffer` is the single copy).
- One handler per event (re-registration replaces); all callbacks run on the runtime (libuv) thread — not safe to call from arbitrary OS threads; `address()` returns the bound `{ address, port, family }` and throws when not bound; `close()` is idempotent and fires `"close"` once.
- Not supported: multicast / broadcast options, `setMulticastTTL`, dual-stack, `connect()` / `disconnect()`, packet-info. Depending on the family for `bind`/`send` address forms.

### TLS over raw sockets — `connectTls` / `createTlsServer` / `TlsSocket`

Named import: `import { connectTls, createTlsServer, TlsSocket } from "std/network"`. These ride the same vendored TLS engine (OpenSSL) that `fetch("https://…")`, `wss://`, and `createServer({ tls })` use.

```ts
import { connectTls, createTlsServer } from "std/network";

const server = createTlsServer({ cert: "cert.pem", key: "key.pem" }, (socket) => {
  socket.on("data", (chunk) => socket.write(chunk));
});
server.listen(443, () => console.log("listening"));

const socket = connectTls({ host: "example.com", port: 443 });   // or connectTls("example.com", 443)
socket.on("secureConnect", () => socket.write("hello"));
socket.on("error", (err) => console.log(err.message));           // "TLSError: [CERT_UNTRUSTED] ..."
```

**`connectTls(options | host, port?, options?)`** — returns the `TlsSocket` immediately (like `connectTcp`, not a Promise). Throws a `TLSError` synchronously for invalid options or an unavailable backend; handshake/verify failures are delivered on the socket's `"error"` event.

**`createTlsServer(options?, handler?)`** — `handler(socket)` is the `"secureConnection"` listener (also reachable via `on("secureConnection", …)`). Configuration errors (missing/unreadable cert/key, `minProtocol` below TLSv1.2, `maxSendFragment` outside 256..65536, negative limits, server without `cert`/`key`) throw a `TLSError` synchronously; handshake failures arrive as socket `"error"` events.

**`TlsOptions`** (Node-style names): `host`, `port` (default `443`), `servername` (SNI override; `""` = `host`), `ca` / `cert` / `key` / `keyPassphrase` (PEM file paths or inline PEM text), `rejectUnauthorized` (default `true`), `checkServerIdentity` (default `true`), `minProtocol` (default `"TLSv1.2"`; TLS1.0/1.1 floors are refused), `maxProtocol` (default `"TLSv1.3"`), `alpnProtocols`, `ciphers`, `maxSendFragment` (default `16384`), `handshakeTimeoutMs` (default `10000`; `0` = server default, never infinite), `maxHandshakesPerSecond` (default `50`, per-server token bucket), `maxConcurrentHandshakes` (default `128`), `allowHalfOpen`, `readable`, `writable`. Note: `createServer({ tls })` / `new WebSocketServer({ port, tls })` take **file paths only** — these sockets' inline-PEM freedom does not apply there.

**`TlsSocket`** mirrors `TcpSocket` member for member — `write` / `end` / `close` / `destroy` / `pause` / `resume` / `setTimeout` / `setNoDelay` / `setKeepAlive`, `connect`, the events `"data"`, `"end"`, `"close"`, `"connect"`, `"error"`, `"timeout"`, and the properties `connecting` / `destroyed` / `readable` / `readableEnded` / `writable` / `writableEnded` / `remoteAddress` / `remotePort` / `localAddress` / `localPort` / `bytesRead` / `bytesWritten` — plus the TLS additions: event `"secureConnect"` (fires once the handshake completes; `"connect"` fires with it), `authorized()`, `encrypted()`, `alpnProtocol()`, `servername()`, `getProtocol()`, `getCipher()` → `{ name, version, standardName }`, `getPeerCertificate(raw?)` → `{ subject, issuer, serialNumber, fingerprint, notBefore, notAfter, pem? }`, `setMaxSendFragment(n)` / `getMaxSendFragment()`. Deliberate differences from `TcpSocket`: `write()` before `"secureConnect"` is **dropped** (Node buffers it) and emits `"error"` (`ERR_TLS_NOT_CONNECTED`) instead; `bytesRead()` counts **ciphertext** bytes, `bytesWritten()` plaintext — they are not on the same side of the engine.

**`TlsServer`**: events `"secureConnection"` (a `TlsSocket`), `"error"`, `"close"`; `listen(port, callback?)` / `listen(port, host, callback?)` (IP literal host), `close(callback?)` (stop accepting, destroy in-flight handshakes; established sockets are the caller's job), `addressPort()`.

**`TLSError`** — the `Error` object every TLS failure is delivered as: thrown from the factories, passed to `"error"` listeners. `name` is `"TLSError"`; the machine code travels in the message as `"[CODE] ..."`, e.g. `"[CERT_UNTRUSTED] ..."`. Codes: `CERT_UNTRUSTED`, `ERR_TLS_HANDSHAKE_TIMEOUT`, `ERR_TLS_HANDSHAKE_RATE_LIMITED`, `ERR_TLS_HANDSHAKE_FAILED`, `ERR_TLS_PROTOCOL_TOO_OLD`, `ERR_TLS_NO_PEER_CERTIFICATE`, `ERR_TLS_NOT_CONNECTED`, `ERR_TLS_SOCKET_DESTROYED`, `ERR_TLS_INVALID_OPTIONS`, `ERR_TLS_BACKEND_UNAVAILABLE` (the fail-closed stub backend — builds without the OpenSSL archives installed never silently downgrade to plaintext).

Deliberate limits: one certificate/key per `TlsServer` (no per-SNI callback), no session resumption or tickets, no client-cert request, no OCSP stapling; `setMaxSendFragment` after the handshake is stored but only applied to the next connection; the rate limiter is per-server and in-process.

### What to use when

- HTTP(S) client — `fetch` (see **Fetch**); HTTPS is verified against the embedded CA bundle by default.
- WebSocket client/server — `WebSocket` / `WebSocketServer`, including TLS servers (see the WebSocket sections).
- HTTPS server — `createServer({ tls })` or reusable `tls({ ... })` options (see **TLS trust and certificates**), including `new WebSocketServer({ port, tls })`.
- Raw TCP/UDP/TLS sockets — `createTcpServer` / `connectTcp`, `createUdpSocket`, `connectTls` / `createTlsServer` (see **Raw sockets**). When a native library already has a socket and a non-blocking step API, `std/io` exposes the reactor primitives instead (see [I/O readiness](./18-io.md)).
- Hostname resolution — `lookup`.

Note that `createServer({ tls })` / `new WebSocketServer({ port, tls })` take PEM **file paths** only — the raw TLS sockets are the path for inline PEM material (see **TLS over raw sockets**).

Treat network responses as external input. Check status codes, validate parsed JSON, and set a timeout when an operation must have a bounded duration. Network operations may fail because of DNS, connection, timeout, protocol, or remote-server errors. Catch errors at a layer that can retry safely or report context.

## Resource lifetime

Close WebSocket connections and HTTP servers explicitly. Avoid starting a listener as a side effect of importing a module; create and listen to a server from the program's startup flow so the lifecycle is visible.

## Requirements and platforms

Networking is built on the compiler's bundled libuv and OpenSSL (TLS 1.2 floor), and HTTPS verification trusts an embedded Mozilla CA bundle with an `SSL_CERT_FILE` override. The supported targets are Windows x64 and Linux x64; Windows/Linux ARM64 packages exist but are untested.

## Related pages

- [I/O readiness](./18-io.md) — reactor primitives for native socket libraries
- [JSON](./09-json/index.md) — `response.json<T>()` parsing
- [URL extensions](./24-url-extensions.md) — URL handling behind fetch and servers
- [Cryptography](./10-crypto.md) — key material and hashes
