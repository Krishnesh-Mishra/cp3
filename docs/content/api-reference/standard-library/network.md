---
title: Network
---
`std/network` provides HTTP client and server APIs, WebSockets, raw TCP/UDP/TLS sockets, DNS and middleware. Import named bindings:

```ts
import { fetch, lookup, WebSocket, WebSocketServer, createServer, tls, Router, static, cors, bodyLimit, cookieParser, compression, Headers, Request, Response, FormData, AbortSignal } from "std/network";
```

Raw-socket names (`createTcpServer`, `connectTcp`, `TcpSocket`, `TcpServer`, `createUdpSocket`, `UdpSocket`, `createTlsServer`, `connectTls`, `TlsSocket`, `TlsServer`) are exported since v0.2.1. `std/network/types` publishes these class names for annotation positions only (annotations; no runtime surface).

Numeric widths: a `typescript` package keeps `number`; a `native` package uses exact widths (`status` and ports are `u16`, the server option `threads` is `u8`, byte counts are `usize`/`u64`). Network operations fail for DNS, connection, timeout, protocol and certificate reasons; check status codes and treat bodies as external input.

## HTTP response compression

| API | Signature | Behavior |
| --- | --- | --- |
| `compression` | `compression(options?): Middleware` | Use with `app.use(...)` to negotiate `br`, `gzip`, or `deflate` for eligible responses. |
| `HttpResponse.flush` | `flush(): undefined` | Sends pending encoder output after `write()` while keeping the response open. |

See [response compression](../../standard-library/13-network.md#response-compression) for defaults, filters, and streamed responses.

## `fetch`

| Member | Signature | Notes |
| --- | --- | --- |
| `fetch` | `fetch(url: string, init?): Promise<FetchResponse>` | `http://` and `https://`; https verifies the server certificate (see TLS trust) |
| `init` | `{ method?, headers?: Map<string, string>, body?, timeout?, signal? }` | `timeout` in milliseconds (`0` = no timeout); `init.signal` applies the `AbortSignal` as the request timeout |
| `FetchResponse.ok` | `ok: boolean` | `false` for failed HTTP statuses — the promise still resolves |
| `FetchResponse.status` | `status: u16` | |
| `FetchResponse.statusText` | `statusText: string` | |
| `FetchResponse.headers` | `headers: Map<string, string>` | |
| `FetchResponse.text()` | `text(): Promise<string>` | Body buffered before resolve |
| `FetchResponse.json<T>()` | `json<T>(): Promise<T>` | Scalar or reified interface shapes |
| `FetchResponse.arrayBuffer()` | `arrayBuffer(): Promise<Buffer>` | |

`AbortSignal.timeout(ms: number): AbortSignal` creates a timeout signal; instance member `aborted: boolean`. `Headers` (`get`/`has`/`set`/`append`/`delete`), `FormData` (`append`/`get`/`has`/`set`/`delete`), `Request` (`url`, `method`, `headers`, `signal`, `text()`, `json()`, `arrayBuffer()`) and `Response` (`ok`, `status`, `statusText`, `headers`, `url`, `text()`, `json()`, `arrayBuffer()`) are constructed with `new`; each map get returns the first value.

## TLS trust and certificates

`fetch("https://…")`, `wss://` and TLS servers verify peers by default (embedded Mozilla CA bundle, SNI hostname match, TLS1.2 floor); no filesystem dependency for public CAs.

- `SSL_CERT_FILE=/path/to/bundle.pem` replaces the embedded bundle (corporate/private PKI); if it fails to load, verification falls back to the embedded bundle.
- `createServer({ tls })` / `new WebSocketServer({ port, tls })` take PEM **file paths** only (`cert`, `key`) — inline PEM strings throw `ERR_TLS_INVALID_OPTIONS`. `ca` (mTLS client-cert CA list) and `passphrase` (on an encrypted key) are accepted.
- `minProtocol`: `"TLSv1.2"` (default) or `"TLSv1.3"`; lower floors throw `ERR_TLS_INVALID_OPTIONS`.
- Fail closed: misconfiguration throws `ERR_TLS_INVALID_OPTIONS` synchronously at construction; a handshake verification failure surfaces as `TLSError` with `[CODE] message` (e.g. `[CERT_UNTRUSTED] …`). On a build without a TLS backend, TLS entry points throw `ERR_TLS_BACKEND_UNAVAILABLE`. An ARM64 build with OpenSSL exists but is untested on hardware.

`tls(options?)` builds a reusable options object for `createServer({ tls })` / `new WebSocketServer({ port, tls })`. The keys it produces (typed): `cert`, `key`, `ca`, `passphrase`, `minProtocol`, `servername`, `rejectUnauthorized`, `checkServerIdentity`. The same object can be inlined; `tls: true` means "TLS with default options" and requires `cert`/`key` at runtime.

## WebSocket client

`new WebSocket(url: string, protocols?: string | string[], options?: { headers?: Map<string, string> | Headers, origin?: string, maxPayload?: number, handshakeTimeout?: number, perMessageDeflate?: boolean | { enabled?: boolean, level?: number, threshold?: number, clientNoContextTakeover?: boolean, serverNoContextTakeover?: boolean, serverMaxWindowBits?: number, concurrencyLimit?: number }, skipUTF8Validation?: boolean }): WebSocket` — `ws://` or `wss://`; the server certificate is verified exactly like `https://`. `protocols` offers subprotocol names; the negotiated one lands on `protocol`. `options.headers` are extra handshake lines (framing-owned names skipped), `origin` sends one `Origin:` header, `maxPayload` caps inbound frames (default 16 MiB), `handshakeTimeout` (ms) fails a stalled handshake before open, `perMessageDeflate` offers the `permessage-deflate` extension (negotiation only — client frames stay uncompressed), and `skipUTF8Validation` is accepted as a no-op.

| Member | Signature | Notes |
| --- | --- | --- |
| `readyState` | `number` | `0` CONNECTING, `1` OPEN, `2` CLOSING, `3` CLOSED; `close()` sets CLOSING synchronously |
| `url` | `string` | The constructor URL |
| `protocol` | `string` | The negotiated subprotocol, `""` when none |
| `extensions` | `string` | The negotiated `Sec-WebSocket-Extensions` value, `""` when none (client-side; always `""` on server-accepted sockets) |
| `bufferedAmount` | `number` | Payload bytes queued by `send`/`ping`/`pong` but not yet written out |
| `CONNECTING` / `OPEN` / `CLOSING` / `CLOSED` | `number` | Ready-state constants (`0`/`1`/`2`/`3`), on the instance and as `WebSocket.*` statics |
| `on` | `on(event: string, listener): void` | One handler slot per event — re-registering replaces |
| `send` | `send(data: string \| Buffer): void` | Throws unless OPEN |
| `ping` / `pong` | `ping(data?: string \| Buffer): void` / `pong(data?: string \| Buffer): void` | Control frames; payloads over 123 bytes throw; both throw unless OPEN |
| `close` | `close(code?: number, reason?: string): void` | Closing handshake (default code `1000`); before OPEN it aborts the attempt (close event reports `1006`) |
| `terminate` | `terminate(): void` | Drops the transport with no close frame (peer sees `1006`) |

Events: `"open"` (wait for it before sending), `"message"` (text frames as strings, binary as `Buffer`, picked by the handler parameter shape), `"ping"` / `"pong"` (control-frame payloads delivered the same way; pings are still auto-ponged), `"close"` (`(code, reason)`), `"error"`, `"unexpected-response"` (`(statusCode, statusText)` on a non-101 handshake answer, before `"error"`/`"close"`). An open socket keeps the event loop alive; close it when done.

## WebSocket server

`new WebSocketServer(options: { port: number, path?: string, tls?, host?: string, protocols?: string[], maxPayload?: number, perMessageDeflate?: boolean | { enabled?: boolean, level?: number, threshold?: number, clientNoContextTakeover?: boolean, serverNoContextTakeover?: boolean, serverMaxWindowBits?: number, concurrencyLimit?: number }, verifyClient?: (info: { origin: string, secure: boolean, req: HttpRequest }) => boolean, handleProtocols?: (protocols: string[], req: HttpRequest) => string, backlog?: number, clientTracking?: boolean }): WebSocketServer` — `path` defaults to `"*"`, `host` defaults to all interfaces, `maxPayload` defaults to 16 MiB (larger messages are never delivered; the connection is closed instead); `tls` enables TLS (inline options object or `tls({...})`; PEM **file paths**); `protocols` is the subprotocol allow-list — negotiation picks the first client-offered protocol present in the list. `perMessageDeflate` negotiates the extension (no-context-takeover/`concurrencyLimit` selects dedicated streams; `serverMaxWindowBits` 9–15 picks the dedicated window; `level`/`threshold`/numeric `concurrencyLimit` are accepted and ignored — uWS has no counterparts, and its `UWS_NO_ZLIB` mock streams negotiate but pass bytes through). `verifyClient` returning `false` answers `401` without upgrading. `handleProtocols` (chosen `""` = none) overrides the allow-list pick. `backlog` is accepted and ignored (no uWS listen overload takes one). `clientTracking: false` makes `clients()` always return `[]`.

| Member | Signature | Notes |
| --- | --- | --- |
| `on` | `on(event: string, listener): void` | `"connection"` fires with `(ws, req?)`; `"listening"` (`()`) and `"error"` (`(message: string)`) for the bind outcome — delivered at registration when the synchronous bind already happened, otherwise a listen failure throws from `port()`/`clients()` |
| `clients` | `clients(): WebSocket[]` | The live connection handles (`[]` always when `clientTracking: false`) |
| `port` | `port(): number` | The bound port |
| `close` | `close(): void` | Stops the listener and its connections |

The connection request `req` is populated from the upgrade: `method`, `path` (query excluded), `originalUrl`, `query`/`headers`/`cookies` as `Map<string, string>` (header names lower-cased; cookies only when a `Cookie` header was sent), `ip`, and `protocol` (`"ws"` or `"wss"`). Server connections use the same `WebSocket` handle surface as the client, events included.

## HTTP server — `createServer`

`createServer(options?): HttpServer` — options object, all optional: `threads` (integer ≥ 1), `tls` (`true`, an inline options object, or a `tls({...})` value — file paths only), `cors` (`{ origin?, methods?, headers?, credentials?, maxAge? }`), `static` (directory path), `bodyLimit` (maximum request-body bytes), `trustProxy` (honors `X-Forwarded-Proto`), `views` (template directory for `res.render`), `onError` (`(err, req, res) => void`). An empty object is valid. Route handlers are synchronous or `Promise<undefined>`; routes and middleware run in registration order; an unhandled chain returns 404; bodies over `bodyLimit` are rejected with 413; CORS preflights are answered by the cors middleware alone.

| Member | Signature | Notes |
| --- | --- | --- |
| `get` / `post` / `put` / `delete` / `patch` / `head` / `options` / `any` | `(path: string \| string[], handler \| handler[]) => void` | Route registration; array paths register once per element, handler arrays run in order. One-argument `get(name)` reads a setting instead |
| `all` | `(path: string \| string[], handler \| handler[]) => void` | All methods |
| `use` | `use(middleware)` / `use(prefix: string, middleware)` / `use(router: Router)` / `use(prefix: string, router: Router)` / `use(subApp: HttpServer)` / `use(prefix: string, subApp: HttpServer)` | Mount middleware, a router, or a sub-app (routes copied at mount time with the prefix prepended) |
| `enable` / `disable` | `(name: string) => HttpServer` | App settings |
| `enabled` / `disabled` | `(name: string) => boolean` | |
| `set` | `set(name: string, value) => HttpServer` | Chainable app settings (e.g. `"secret"` for signed cookies, `"trust proxy"`, `"view engine"`, `"views"`). Values are scalars or string arrays; function values are rejected |
| `engine` | `engine(ext: string, fn: (file: string, options) => string) => HttpServer` | View engine registration (unified with `webserver()`) |
| `locals` / `settings` | `Locals` / settings table | `app.locals` bag and the settings table `app.get`/`app.set` address |
| `render` | `render(view: string, options?): string` | Renders through this app's engines/locals, returns the HTML |
| `route` | `route(path: string): RouteChain` | `.get/.post/...` chains, handler or handler array, returning the chain |
| `param` | `param(name: string, (req, res, next, value) => void): void` | Route-param hook |
| `onError` | `onError((err, req, res) => void): void` | Error handler |
| `listen` | `listen(port: number, callback?: () => void): void`; `listen(port, host: string, callback?)`; `listen(port, host: string, backlog: number, callback?)` | Ports are `u16` in a `native` package, `number` in a `typescript` package. Port `0` binds an ephemeral port. Backlog is accepted for parity (no uWS backlog knob) |
| `addressPort` | `addressPort(): number` | The bound port after a successful listen (0 before/failure) |
| `on` | `on("listening", cb)` / `on("error", (message: string) => void)` | Listen lifecycle; without an error handler a failed bind throws |
| `path` / `mountpath` | `path(): string` / `mountpath: string` | Mount path (`"/"` at the top level; the prefix when mounted) |
| `close` | `close(): void` | Stops the listener and connections |

### Request (`HttpRequest`)

| Member | Type | Notes |
| --- | --- | --- |
| `method` / `path` | `string` | |
| `params` / `query` / `headers` / `cookies` / `signedCookies` | `Map<string, string>` | Route params; query string; headers; parsed `Cookie` values; verified signed cookies (`s:` values against the `secret`) — tampered ones are omitted |
| `baseUrl` / `originalUrl` | `string` | Mount-path reads (router) |
| `ip` / `protocol` | `string` | `protocol` is `http` unless `trustProxy` sees `X-Forwarded-Proto` |
| `get(name)` / `header(name)` | `(name: string) => string` | Header value, `""` when absent |
| `host` | `string` | Alias of `hostname` (Host without the port) |
| `ips` | `string[]` | Trust-proxy-resolved chain, client first (`[ip]` without trust proxy) |
| `url` | `string` | `baseUrl + path + query string` |
| `route` | `string` | The matched route pattern (e.g. `/users/:id`) |
| `app` | `HttpServer` | The handling server (`req.app.path()` is the mount path) |
| `range(size)` | `(size: number) => RangeSpec[]` | Parsed `Range` header (`start`/`end`, clamped); `[]` when absent/invalid |
| `body` | buffered body | Bodies are buffered before dispatch |
| `text()` | `Promise<string>` | |
| `json<T>()` | `Promise<T>` | |

### Response (`HttpResponse`)

| Member | Signature | Notes |
| --- | --- | --- |
| `status` | `status(code: number): HttpResponse` | Chainable; chainable with `header` |
| `header` | `header(name: string, value: string): HttpResponse` | Chainable |
| `cookie` | `cookie(name: string, value: string, options?): HttpResponse` | Options: `maxAge?` (seconds), `path?`, `domain?`, `secure?`, `httpOnly?`, `signed?`, `sameSite?` |
| `clearCookie` | `clearCookie(name: string, options?): HttpResponse` | |
| `redirect` | `redirect(url: string, status?: number): void` | Terminal |
| `text` | `text(text: string, status?: number): void` | Terminal |
| `json` | `json(payload?, status?: number): void` | Terminal; object/array literals are lowered natively |
| `send` | `send(payload?: unknown): void` | Terminal. String → `text/html`, Buffer → `application/octet-stream`, object/array/other → JSON, number → pinned status + empty body, no argument → buffered/empty |
| `sendStatus` | `sendStatus(code: number): void` | Terminal; reason phrase as a `text/plain` body |
| `jsonp` | `jsonp(payload, status?: number): void` | Terminal; `callback(<json>);` (`text/javascript`) when the query carries `callback`, else plain JSON |
| `statusMessage` | `statusMessage: string` | Writable reason phrase for the status line (`""` = default) |
| `write` | `write(chunk: string \| Buffer): void` | Chunked write |
| `end` | `end(): void` | Terminates chunked writes |
| `sendFile` | `sendFile(path: string): void` | |
| `set` / `append` / `get` / `type` | `set(field, value?)`, `append(name: string, value: string)`, `get(name: string): string`, `type(mime: string)` | Chainable/typed header helpers |
| `render` | `render(view: string, options?): void` | Serves from the configured `views` directory |
| `format` / `download` / `attach` / `links` / `location` / `vary` | `format(obj): void`; `download(path, filename?): void`; `attach(path): HttpResponse`; `links(obj): HttpResponse`; `location(url): HttpResponse`; `vary(field): HttpResponse` | Rendering and download helpers |
| `headersSent` | `headersSent: boolean` | |

The first terminal response operation wins; later attempts do not start a new response.

## `Router` and middleware

`new Router(options?): Router` — a mountable route set with the same verbs (`get`/`post`/`put`/`delete`/`patch`/`head`/`options`/`all`), `use`/`use(prefix, …)`/`param`/`route(path)` chains, plus `handle`/`handler`/`mountMiddleware`. Mount with `app.use("/prefix", router)`; `:name` params, `:name?` optional params, `*name` named wildcards, `:name(regex)` constrained segments, `*` patterns and `strict`/`caseSensitive` follow Express-style semantics. Middleware factories: `static(dir)` (serve files), `cors(options)` (answers `OPTIONS` preflights and stamps CORS headers), `bodyLimit(n)` (413 over the limit), `cookieParser()` (fills `req.cookies`; `cookieParser(secret)` verifies signed cookies).

## DNS — `lookup`

`lookup(hostname: string): Promise<string>` — resolves to the **first** address via `getaddrinfo`; rejects with an `Error` naming the hostname. No options object, no callback form, no `lookupAll`.

## Raw sockets (since v0.2.1)

`createTcpServer(options?): TcpServer` — options: `threads` (`SO_REUSEPORT` handles on one shared loop, **not** threads; `1..64`, other values throw), `maxConnections` (`0` = unlimited; over-cap accepts are closed without events), `idleTimeout` (ms; `0` = disabled), `maxWriteBuffer` (bytes; `0` = unbounded). `TcpServer`: `listen(port, callback?)` / `listen(port, host, callback?)` (`0.0.0.0` / IPv4 literal; bind failures throw synchronously); `close()` (listeners **and** every live connection); `listening(): boolean`; `addressPort(): u16` (resolves `listen(0)`); `connectionCount(): number`; events `"connection"` (a `TcpSocket`), `"listening"`, `"close"`, `"error"`.

`TcpSocket` (via `new TcpSocket(host, port, timeout?)` or `connectTcp`): events `"data"` (`string` or `Buffer`, raw segments, no framing), `"end"`, `"close"`, `"drain"`, `"connect"`, `"error"` (an `Error` whose Node-style code is a message prefix). Methods: `write(chunk: string | Buffer): boolean` (`false` = queued bytes reached `maxWriteBuffer`; bytes are always queued unless closed/ended — then `false` without queueing); `end([data])`; `close()`; `pause()`/`resume()`; `isPaused()`/`isClosed()`/`isConnected()`; `bufferedBytes(): number`; `remoteAddress()`/`localAddress()` (`"ip:port"`, `""` when not connected); `remotePort()`/`localPort()`.

`connectTcp(options)` / `connectTcp(host, port, timeout?)` — **not a Promise**; the socket returns immediately and outcomes arrive via `"connect"`/`"error"`/`"close"`. `timeout` defaults to `10000` (`0` = OS TCP timeout); DNS is IPv4-only and rejects IPv6 literals; port `0` is rejected.

`createUdpSocket(type: "udp4" | "udp6"): UdpSocket` — anything else throws. Members: `on("message", (msg: Buffer, from: { address, port, family }) => void)`; `bind(port)` / `bind(port, address)` (numeric IP literal) / `bind(port, callback?)`; `send(data: string | Buffer, port, address)` (fire-and-forget; send-time failures go to `"error"`); `address(): { address, port, family }`; `close()`; `bound(): boolean`. No multicast, no dual-stack, no `connect()`.

TLS over raw sockets (same vendored OpenSSL as `fetch("https://…")`): `connectTls(options | host, port?, options?): TlsSocket` (not a Promise; throws `TLSError` synchronously on invalid options/unavailable backend; handshake failures via `"error"`); `createTlsServer(options?, handler?): TlsServer` (`handler(socket)` is the `"secureConnection"` listener; configuration errors throw synchronously). `TlsOptions` keys: `host`, `port` (default `443`), `servername`, `ca`/`cert`/`key`/`keyPassphrase` (PEM paths **or** inline PEM), `rejectUnauthorized` (default `true`), `checkServerIdentity`, `minProtocol` (default `"TLSv1.2"`), `maxProtocol` (default `"TLSv1.3"`), `alpnProtocols`, `ciphers`, `maxSendFragment`, `handshakeTimeoutMs` (default `10000`), `maxHandshakesPerSecond` (default `50`), `maxConcurrentHandshakes` (default `128`), `allowHalfOpen`, `readable`, `writable`. Note: `createServer({ tls })` takes file paths only — inline PEM belongs to these sockets.

`TlsSocket` mirrors `TcpSocket` — `write`/`end`/`close`/`destroy`/`pause`/`resume`/`setTimeout`/`setNoDelay`/`setKeepAlive`, `connect`, events `"data"`, `"end"`, `"close"`, `"connect"`, `"error"`, `"timeout"`, properties `connecting`/`destroyed`/`readable`/`readableEnded`/`writable`/`writableEnded`/`remoteAddress`/`remotePort`/`localAddress`/`localPort`/`bytesRead`/`bytesWritten` — plus `"secureConnect"`, `authorized()`, `encrypted()`, `alpnProtocol()`, `servername()`, `getProtocol()`, `getCipher(): { name, version, standardName }`, `getPeerCertificate(raw?): { subject, issuer, serialNumber, fingerprint, notBefore, notAfter, pem? }`, `setMaxSendFragment(n)` / `getMaxSendFragment()`. Differences from `TcpSocket`: `write()` before `"secureConnect"` is dropped (emits `"error"` `ERR_TLS_NOT_CONNECTED`); `bytesRead()` counts ciphertext, `bytesWritten()` plaintext.

`TlsServer`: events `"secureConnection"` (a `TlsSocket`), `"error"`, `"close"`; `listen(port, callback?)` / `listen(port, host, callback?)`; `close(callback?)`; `addressPort()`. `TLSError` — every TLS failure: `name` is `"TLSError"`, the code travels in the message (`[CERT_UNTRUSTED] …`, `[ERR_TLS_HANDSHAKE_TIMEOUT] …`, `[ERR_TLS_INVALID_OPTIONS] …`, `[ERR_TLS_NOT_CONNECTED] …`, …). One certificate/key per server; no SNI callback, no session resumption, no client-cert request, no OCSP.

Behavior details: [guide](../../standard-library/13-network.md)
