---
title: Network
---
`std/network` provides networking facilities: an HTTP client (`fetch`), an HTTP server, WebSocket client and server endpoints, DNS name resolution, and raw TCP, UDP and TLS sockets. The facilities form layers of increasing directness, from request/response exchanges through the HTTP server to raw byte streams.

Import the required names from `"std/network"`:

```ts
import { fetch, lookup, lookupAll, WebSocket, WebSocketServer, createServer, webserver, tls, Router, static, cors, bodyLimit, cookieParser, compression, json, urlencoded, text, raw, multipart, Headers, Request, Response, FormData, AbortSignal, AbortController, createTcpServer, connectTcp, TcpSocket, TcpServer, createUdpSocket, UdpSocket, createTlsServer, connectTls, TlsSocket, TlsServer } from "std/network";
```

The same names are also importable from narrower subpaths: `std/network/fetch` (fetching pieces), `std/network/websocket`, `std/network/server`, `std/network/middleware`, and `std/network/transport` (DNS + raw sockets). `std/network/types` publishes class names for type positions only — no runtime surface. The full treatment is in the [network guide](/standard-library/13-network); this page is a lookup table.

Number widths: exact widths are used throughout (statuses and ports are `u16`, the HTTP option `threads: 1` uses `u8`, byte counts are `usize`/`u64`). Network operations can fail from DNS, connection, timeout, protocol and certificate errors; status codes must be checked and bodies treated as untrusted input.

## Fetching a web page (`fetch`)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `fetch` | `fetch(url: string, init?): Promise<FetchResponse>` | A web address (`http://` or `https://`); optional settings object | `Promise<FetchResponse>` | Downloads the address and returns the response. `https` addresses have their server certificates verified (see TLS trust below). |
| `init` | `{ method?, headers?, body?, timeout?, signal?, tls?, redirect?, duplex?, mode?, credentials?, cache?, referrer?, integrity?, keepalive? }` | Optional settings: the HTTP method, header pairs, a request body, a timeout in milliseconds (`0` = no timeout), an `AbortSignal` (below) that cancels by timeout, per-request `tls` tweaks, redirect handling, `duplex: "half"` for streaming bodies, and the stored-only fields (`mode`, `credentials`, `cache`, `referrer`, `integrity`, `keepalive` — accepted and carried, not acted on) | — | Customises a fetch request. A signal attached here acts as the request's timeout and cancellation mechanism. |

The returned value (`FetchResponse`) has the following members:

| Name | Type | What it is |
| --- | --- | --- |
| `ok` | `bool` | Yes when the status is a success (200–299). A failed status still *resolves* — "the server answered with an error page" is a successful fetch. |
| `status` | `u16` | The HTTP status code (200, 404, 500, …). |
| `statusText` | `string` | The reason phrase the server sent (like `"Not Found"`). |
| `headers` | `Headers` | The response headers — see the `Headers` row group below. |
| `url` | `string` | The final address after any redirects. |
| `redirected` | `bool` | Yes if any redirect was followed to get here. |
| `type` | `string` | The response kind, for example `"basic"`, `"cors"` or `"error"`. |
| `body` | `FetchBodyStream` | A streaming handle over the body: subscribe with `body.on("data" \| "end" \| "error", …)` or stop it with `cancel()`. |

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `text()` | `text(): Promise<string>` | — | `Promise<string>` | The whole body as text. The fetch promise resolves at the response head (status and headers); readers wait for the body to complete. One body, one reader: a second read rejects with "body already used" (use `clone()` first for two reads). |
| `json<T>()` | `json<T>(): Promise<T>` | — | `Promise<T>` | The body parsed as JSON and checked against shape `T`. |
| `arrayBuffer()` | `arrayBuffer(): Promise<Buffer>` | — | `Promise<Buffer>` | The body as raw bytes in a `Buffer`. |
| `blob()` | `blob(): Promise<Blob>` | — | `Promise<Blob>` | The body as a `Blob` (see [binary data](./buffer.md)). |
| `bytes()` | `bytes(): Promise<Buffer>` | — | `Promise<Buffer>` | The body as raw bytes, like `arrayBuffer()`. |
| `formData()` | `formData(): Promise<FormData>` | — | `Promise<FormData>` | The body parsed as a multipart form (file uploads and the like). |
| `clone()` | `clone(): Response` | — | `Response` | An independent copy with its own unread body; the original stays readable. |

## Cancelling fetches (`AbortSignal` / `AbortController`)

An *abort signal* is a cancellation mechanism: pass it to `fetch(url, { signal })` to cancel the request. Signals are obtained in three ways: from a timeout, from a manually controlled `AbortController`, or by combining existing signals:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `AbortSignal.timeout` | `AbortSignal.timeout(ms: f64): AbortSignal` | Milliseconds to wait | `AbortSignal` | A signal that switches itself off after the delay. |
| `AbortSignal.any` | `AbortSignal.any(signals: AbortSignal[]): AbortSignal` | A list of signals | `AbortSignal` | A combined signal that switches off as soon as *any* source does (immediately, if one already has). |
| `new AbortController` | `new AbortController(): AbortController` | — | `AbortController` | A hand-held switch with two parts (next rows). |
| `controller.signal` | `signal: AbortSignal` | — | `AbortSignal` | The signal to hand to `fetch` and friends. |
| `controller.abort` | `abort(reason?: string): undefined` | An optional reason text | `undefined` | Switches the signal off: in-flight fetches using it fail, and listeners (below) run. |
| `signal.aborted` | `aborted: bool` | — | `bool` | Yes once the signal has switched off. |
| `signal.reason` | `reason: string` | — | `string` | The reason passed to `abort(reason)`, or `""` when not aborted. |
| `signal.throwIfAborted` | `throwIfAborted(): undefined` | — | `undefined` | Throws if the signal is off; does nothing otherwise. A ready-made checkpoint inside long work. |
| `signal.onabort` | `onabort: () => undefined` | — | `() => undefined` | Assign a function here and it runs once when the signal switches off. |
| `signal.addEventListener` | `addEventListener(type: string, listener: () => undefined): undefined` | The event name (`"abort"`) and a function | `undefined` | The other way to register a switch-off listener. |

## Headers, form data, Request and Response objects

These four classes model the components of an HTTP message. They are constructed with `new`: `new Headers()`, `new Request(url, init?)` (a URL is required; omitting it is an arity error), `new Response(...)`, `new FormData()`. A `fetch` result is a `Response`.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Headers.get` | `get(name: string): string` | A header name | `string` | The first value stored under that (case-insensitive) name, or `""` when absent. |
| `Headers.has` | `has(name: string): bool` | A header name | `bool` | Yes if the header is present. |
| `Headers.set` | `set(name: string, value: string): undefined` | A name and value | `undefined` | Sets the header, replacing any existing values. |
| `Headers.append` | `append(name: string, value: string): undefined` | A name and value | `undefined` | Adds another value under the name. |
| `Headers.delete` | `delete(name: string): undefined` | A name | `undefined` | Removes the header. |
| `Headers.toMap` | `toMap(): Map<string, string>` | — | `Map<string, string>` | The headers as a plain lookup table. |
| `Headers.entries` | `entries(): [string, string][]` | — | `[string, string][]` | `[name, value]` pairs in order (duplicate names kept). |
| `Headers.keys` | `keys(): string[]` | — | `string[]` | The header names in order. |
| `Headers.values` | `values(): string[]` | — | `string[]` | The header values in order. |
| `Headers.getSetCookie` | `getSetCookie(): string[]` | — | `string[]` | Every `Set-Cookie` value separately (one entry per cookie, uncombined). |
| `Headers.forEach` | `forEach(callback: (value: string, name: string, headers: Headers) => undefined): undefined` | A function | `undefined` | Runs the function per entry — value first, then name. |
| `FormData.append` | `append(name: string, value: string \| Buffer \| Blob \| File, filename?: string): undefined` | A field name, its value (text, bytes or a file), and optionally a file name | `undefined` | Adds a form field; a `FormData` can itself be a fetch `body`. |
| `FormData.get` | `get(name: string): string \| Blob \| File \| undefined` | A field name | `string \| Blob \| File \| undefined` | The first value under that name, or `undefined`. |
| `FormData.getAll` | `getAll(name: string): (string \| Buffer \| Blob \| File)[]` | A field name | `(string \| Buffer \| Blob \| File)[]` | Every value under that name, in order. |
| `FormData.has` | `has(name: string): bool` | A field name | `bool` | Yes if the field is present. |
| `FormData.set` | `set(name: string, value: string \| Buffer \| Blob \| File, filename?: string): undefined` | A name, value, optional file name | `undefined` | Replaces all values under that name with this one. |
| `FormData.delete` | `delete(name: string): undefined` | A name | `undefined` | Removes the field. |
| `FormData.entries` | `entries(): [string, string \| Buffer \| Blob \| File][]` | — | `[string, …][]` | The `[name, value]` pairs in order. |
| `FormData.keys` | `keys(): string[]` | — | `string[]` | The field names in order. |
| `FormData.values` | `values(): (string \| Buffer \| Blob \| File)[]` | — | `(string \| Buffer \| Blob \| File)[]` | The field values in order. |
| `FormData.forEach` | `forEach(callback: (name: string, value: string \| Buffer \| Blob \| File) => undefined): undefined` | A function | `undefined` | Runs the function per entry — name first, then value. |
| `Request` fields | `url`, `method`, `headers`, `signal`, `mode`, `credentials`, `cache`, `redirect`, `referrer`, `integrity`, `keepalive`, `bodyUsed`, `body` | — | `string` / `Headers` / `AbortSignal` / `bool` / `FetchBodyStream` | What the request carries: its address and method, its headers and cancel signal, the fetch options it was built with (the six string ones), whether it may outlive the page (`keepalive`), whether its body was already read (`bodyUsed`), and the streaming body handle. Body readers `text()`/`json<T>()`/`arrayBuffer()`/`blob()`/`bytes()`/`formData()` and `clone()` work as on `Response`. |
| `Response` fields | `ok`, `status`, `statusText`, `headers`, `url`, `redirected`, `type`, `body` | — | — | Same shape as the fetch result table above — a fetched answer *is* a `Response`. (There is no `bodyUsed` on a fetch `Response`; `bodyUsed` exists on `Request`.) |
| `new Response` | `new Response(body?, init?): Response` | An optional body text and an optional `{ status?, headers? }` object (headers as a `Headers` or a `Map`) | `Response` | Builds a response value locally (fallbacks and test doubles); never touches the network. Default status 200, `type` `"default"`. |
| `Response.json` | `Response.json(data, init?): Response` | Any JSON-model value; optional `{ status?, headers? }` | `Response` | A JSON response value (status 200 by default). |
| `Response.error` | `Response.error(): Response` | — | `Response` | The canonical failure value: status `0`, `ok` false, `type` `"error"`, empty body. |
| `Response.redirect` | `Response.redirect(url: string, status?): Response` | A target address; optional status (302 by default) | `Response` | A redirect response value with that `Location`. |

## TLS trust and certificates (https / wss)

Secure connections verify the other side by default: `fetch("https://…")`, `wss://` sockets and TLS servers check certificates against an embedded Mozilla CA bundle with a TLS 1.2 floor — no certificate files needed for public sites.

- Setting `SSL_CERT_FILE=/path/to/bundle.pem` replaces the embedded bundle (for a company/private CA); if that file fails to load, verification falls back to the embedded bundle.
- `createServer({ tls })` and `new WebSocketServer({ port, tls })` take PEM **file paths** only (`cert`, `key`) — handing them inline PEM text throws `ERR_TLS_INVALID_OPTIONS`. `ca` (client-certificate CAs for mutual TLS) and `passphrase` (encrypted key) are accepted. `tls: true` means "TLS with default options" and still requires `cert`/`key` at run time.
- `minProtocol` is `"TLSv1.2"` (the default) or `"TLSv1.3"`; anything lower throws `ERR_TLS_INVALID_OPTIONS`.
- Misconfiguration fails closed: it throws synchronously when the server/socket is built. A failed handshake reports a `TLSError` whose message starts with a bracketed code, like `[CERT_UNTRUSTED] …`. On a build without a TLS backend, TLS entry points throw `ERR_TLS_BACKEND_UNAVAILABLE`.

`tls(options?)` builds a reusable options object for those server settings. The accepted keys are `cert`, `key`, `ca`, `passphrase`, `minProtocol` (all strings; anything else is a compile error). The value it produces also reads `servername`, `rejectUnauthorized` and `checkServerIdentity` at their defaults. Inlining the same object instead works just as well.

## WebSocket client (live two-way chat)

A WebSocket is a persistent connection in which either side may send at any time, unlike fetch's request/response exchange. `new WebSocket(url, protocols?, options?)` connects to a `ws://` or `wss://` address (certificates verified exactly like `https://`). `protocols` offers subprotocol names (a short list of "which dialect shall we speak?"); the agreed one lands on `protocol`. Useful options: `headers` (extra handshake lines), `origin` (one `Origin:` header), `maxPayload` (cap on incoming message size, default 16 MiB), `handshakeTimeout` (ms before giving up), `perMessageDeflate` (offers message compression — negotiation only on the client), `skipUTF8Validation` (accepted, no effect).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `readyState` | `readyState: f64` | — | `f64` | Connection state: `0` connecting, `1` open, `2` closing, `3` closed. Calling `close()` flips it to closing right away. |
| `url` | `url: string` | — | `string` | The address from the constructor. |
| `protocol` | `protocol: string` | — | `string` | The negotiated subprotocol, or `""` for none. |
| `extensions` | `extensions: string` | — | `string` | The negotiated extensions value, or `""` (client-side; always `""` on server-accepted sockets). |
| `bufferedAmount` | `bufferedAmount: f64` | — | `f64` | Bytes queued by `send`/`ping`/`pong` that are not written out yet (the back-pressure meter). |
| `CONNECTING` / `OPEN` / `CLOSING` / `CLOSED` | `f64` | — | `f64` | The four ready-state constants (0/1/2/3), available on the instance and as `WebSocket.*` statics. |
| `on` | `on(event: string, listener): undefined` | An announcement name and a function | `undefined` | Signs the function up for one announcement (below). One handler slot per announcement — signing up again replaces the old one. |
| `send` | `send(data: string \| Buffer): undefined` | Text or bytes | `undefined` | Sends a message. Throws unless the socket is open. |
| `ping` / `pong` | `ping(data?: string \| Buffer): undefined` / `pong(data?: string \| Buffer): undefined` | Optional small payload (at most 123 bytes) | `undefined` | Sends a control frame ("still alive?" / "yes"). Both throw unless open; pings are still answered automatically. |
| `close` | `close(code?: f64, reason?: string): undefined` | Optional close code (default 1000) and reason text | `undefined` | Starts the polite closing handshake. Before open, it abandons the attempt (the close announcement then reports 1006). |
| `terminate` | `terminate(): undefined` | — | `undefined` | Drops the connection at once, no goodbye frame (the other side sees 1006). |

The available announcements are: `"open"` (safe to send after this), `"message"` (text frames arrive as strings, binary frames as `Buffer`s — selected by handler parameter shape), `"ping"`/`"pong"` (control-frame payloads, delivered the same way), `"close"` (`(code, reason)`), `"error"`, and `"unexpected-response"` (`(statusCode, statusText)` when the handshake was answered with something other than 101 — it fires before `"error"`/`"close"`). An open socket keeps the event loop alive; close it when you are done.

## WebSocket server

`new WebSocketServer(options)` starts a listening socket. Options include `port` (required), `path` (which address path to accept; default `"*"`), `host` (default: all interfaces), `maxPayload` (default 16 MiB — bigger messages are never delivered; the connection is closed), `tls` (as in the TLS section), `protocols` (the subprotocol allow-list; the first client-offered protocol present in it wins), `verifyClient(info)` (return `false` to refuse the upgrade with a 401), `handleProtocols(protocols, req)` (your own pick — `""` means none), `perMessageDeflate`, `clientTracking` (`false` makes `clients()` always answer `[]`), and `backlog` (accepted; currently without effect).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `on` | `on(event: string, listener): undefined` | An announcement name and a function | `undefined` | Listens for `"connection"` (a new socket, plus its request), `"listening"` (bound successfully), and `"error"` (the failure text — delivered at registration if binding already failed synchronously, otherwise a listen failure throws from `port()`/`clients()`). |
| `clients` | `clients(): WebSocket[]` | — | `WebSocket[]` | The live connection handles (`[]` always when `clientTracking: false`). |
| `port` | `port(): f64` | — | `f64` | The bound port. |
| `close` | `close(): undefined` | — | `undefined` | Stops the listener and its connections. |

Each accepted connection is a normal `WebSocket` handle (same members and announcements as the client). Its upgrade request (`req`) carries: `method`, `path` (query excluded), `originalUrl`, `query`/`headers`/`cookies` as `Map<string, string>` (header names lowercased; cookies only when a `Cookie` header arrived), `ip`, and `protocol` (`"ws"` or `"wss"`).

## HTTP server — `createServer` and `webserver()`

`createServer(options?)` builds an HTTP server ("app"). All options are optional: `threads` (omit or pass `1` for a single event loop), `tls` (secure mode — see above), `cors` settings, `static` (a folder to serve files from), `bodyLimit` (maximum request-body size in bytes), `trustProxy` (honour `X-Forwarded-Proto`), `views` (template folder for `res.render`), and `onError(err, req, res)` (custom error page-maker). The `webserver()` factory builds the same kind of app with webserver-style settings (see its table). For multiple HTTP loops, use an [HTTP Worker cluster](/standard-library/25-concurrency/06-http-worker-clusters.md). Each worker has its own module state. A package can make one live object available across workers with a [`SharedResource` handle](./concurrency.md).

Route handlers are functions `(req, res)` — synchronous, or returning `Promise<undefined>`. Routes and middleware run in registration order; if no handler responds, the client receives a 404; bodies over `bodyLimit` are rejected with 413. The config keys `maxConnections`, `idleTimeout`, `maxWriteBuffer`, `timeout`, `json`, `urlencoded` and `timeouts` are accepted and validated but currently inert — they install nothing (use `app.use(json())` and friends for body parsers).

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `get` / `post` / `put` / `delete` / `patch` / `head` / `options` | `(path: string \| string[], handler \| handler[]): undefined` | A route (or list of routes) and handler function(s) | `undefined` | Answers requests with that method and path. Lists of paths register once per path; lists of handlers run in order. With one text argument (`app.get("name")`) it instead reads a setting — see `set` below. |
| `any` | `(path: string \| string[], handler \| handler[]): undefined` | A route and handler(s) | `undefined` | Answers every method on that route. |
| `all` | `(path: string \| string[], handler \| handler[]): undefined` | A route and handler(s) | `undefined` | Another name for "every method" — registers the handler for all of them. |
| `use` | `use(middleware)` / `use(prefix: string, middleware)` / `use(router: Router)` / `use(prefix: string, router: Router)` / `use(subApp: HttpServer)` / `use(prefix: string, subApp: HttpServer)` | Middleware, a router, or a sub-app; optionally under a path prefix | `undefined` | Mounts extra behaviour. A mounted **Router** stays live (routes added later still work; while it runs `req.path` is stripped of the mount prefix and `req.baseUrl` carries it). A mounted **sub-app** is copied at mount time: its currently registered routes enter the parent with the prefix prepended, and routes added afterwards are not picked up. |
| `enable` / `disable` | `(name: string) => HttpServer` | A setting name | The app | Turns a named boolean setting on/off (chainable). `webserver()` reads its routing switches this way (`"strict routing"`, `"case sensitive routing"`). |
| `enabled` / `disabled` | `(name: string) => bool` | A setting name | `bool` | Reads a boolean setting (routing defaults are `false`). |
| `set` | `set(name: string, value) => HttpServer` | A name and a scalar (or list of text) value | The app | Stores an app setting — for example `"secret"` (the cookie-signing secret), `"trust proxy"`, `"view engine"`, `"views"`. Function values are rejected. |
| `engine` | `engine(ext: string, fn: (file: string, options) => string) => HttpServer` | A file ending and a template-producing function | The app | Registers a template engine (the same registration `webserver()` accepts). |
| `locals` | `locals: Locals` | — | `Locals` | A shared store for values used by templates. |
| `settings` | `settings` (table) | — | table | The settings table that one-argument `get(name)`/`set(name, value)` read and write. |
| `render` | `render(view: string, options?): string` | A view name and optional values | `string` | Renders a template through this app's engines/locals and returns the HTML text. |
| `route` | `route(path: string): RouteChain` | A path | `RouteChain` | A chainable route builder: `app.route("/x").get(h).post(h)`, each step returning the chain. |
| `param` | `param(name: string, handler: (req, res, next, value) => undefined): undefined` | A parameter name and a hook | `undefined` | Runs the hook before every route whose pattern contains `:name`, handing it that segment's value. |
| `onError` | `onError((err, req, res) => undefined): undefined` | An error handler | `undefined` | Registers the handler used when a route or middleware blows up. There is one error slot: a second registration (or a 4-argument `use` error helper, or the `onError` config key) replaces the first. A throw after the response was sent cannot rewrite it; with no catcher the server answers 500 `internal server error` for that request only. |
| `httpError` (namespace) | `network.httpError(status: f64, message: string): HttpError` | A status code and a message | `HttpError` | Builds a typed error value to throw: readable `status`/`statusCode`, `expose` (true below 500), `message`, `code`, `stack`. Throwing it does not by itself set the response status — the catcher above decides the answer. (Spelled on the default-import namespace; see the import note at the top of the page.) |
| `listen` | `listen(port: f64, callback?: () => undefined): undefined` · `listen(port, host: string, callback?)` · `listen(port, host: string, backlog: f64, callback?)` | A port (0 = pick a free one), optional host, optional backlog (accepted for parity; currently without effect), optional "ready" callback | `undefined` | Starts accepting connections. Ports are `u16`. |
| `addressPort` | `addressPort(): f64` | — | `f64` | The actually-bound port after a successful listen (0 before listen, or on failure). |
| `on` | `on("listening", cb)` / `on("error", (message: string) => undefined)` | An announcement name and a function | `undefined` | Listen lifecycle announcements. Without an `"error"` listener, a failed bind throws. |
| `path` | `path(): string` | — | `string` | This app's mount path: `"/"` at the top level, the prefix when mounted. |
| `mountpath` | `mountpath: string` | — | `string` | The prefix this app was mounted at (set by `app.use(prefix, subApp)`). |
| `close` | `close(callback?: () => undefined): undefined` | An optional callback | `undefined` | Graceful shutdown: closes the listen socket first (no new connections), allows in-flight requests to finish, then closes the remaining connections and runs the callback once (asynchronously, after drained responses reach their clients). With no callback it drains silently; a second call while draining forces immediate closure. In a Worker cluster, send each worker a drain request and call `close` on that worker's local server. |
| `closeIdleConnections` | `closeIdleConnections(): undefined` | — | `undefined` | Closes tracked keep-alive sockets that have no in-flight request (best effort). |
| `webserver()` (factory) | `webserver(options?): webserverApp` | Webserver-style options/settings | a webserver app value | Builds the router-backed app variant: `set(name, value)` chainable settings (`"secret"`, routing switches), `engine`/`locals`/`settings`/`render`, `enable`/`disable`/`enabled`, `listen(port, callback?)`, `close()`, and the same verbs, `use`, `param`, `route` chains, delegating to an internal `Router` installed on first `listen`. Mounting a `webserver()` app as a sub-app is not supported. |

### The incoming request (`HttpRequest`)

| Name | Type | What it is |
| --- | --- | --- |
| `method` / `path` | `string` | The HTTP method (`"GET"`, `"POST"`, …) and the path, without its query string. |
| `params` | `Map<string, string>` | Values captured from the route pattern (for example, `/users/:id` populates `params.get("id")`). |
| `query` | `Map<string, string>` | The URL's query values (`?a=1&b=2`). |
| `headers` | `Map<string, string>` | Request headers (names lower-cased on fill — ask lower-case; the `get(name)`/`header(name)` rows below are the case-insensitive reads). |
| `cookies` | `Map<string, string>` | Parsed `Cookie` header values (raw, not decoded). |
| `signedCookies` | `Map<string, string>` | The verified signed subset of the cookies (`s:` values checked against the `secret`'); tampered ones are quietly omitted. Empty when no secret is set. |
| `baseUrl` / `originalUrl` | `string` | The mount-prefix chain so far (`""` before any router matches), and the full path as received (no query string). |
| `ip` / `protocol` | `string` | Who connected, and `"http"` — or the forwarded protocol when `trustProxy` sees `X-Forwarded-Proto`. |
| `get(name)` / `header(name)` | `(name: string) => string` | A header's value, or `""` when absent (case-insensitive; unlike the `headers` Map, whose names arrive lower-cased). |
| `host` / `hostname` | `string` | The hostname part of the `Host` header (no port, IPv6 brackets removed); `""` when no `Host` header is present. |
| `secure` | `bool` | Yes when the request arrived over TLS (`protocol` resolved to `"https"`, including a trusted forwarded proto). |
| `subdomains` | `string[]` | Hostname labels left of the last two (`"a.b.example.com"` → `["a", "b"]`); the offset is fixed at 2. |
| `xhr` | `bool` | Yes when `X-Requested-With` is `"XMLHttpRequest"` (case-insensitive). |
| `fresh` / `stale` | `bool` | Conditional-request reads (GET/HEAD only). Current limitation: in a handler the response side of the comparison is empty, so `fresh` answers `false` and `stale` `true` regardless of headers — compare `If-None-Match`/`If-Modified-Since` against your own validators instead. |
| `is(...types)` | `(...types: string) => string` | The first offered content type or extension (`"json"`, `"text/*"`) matching the request `Content-Type`, or `""` when none match. |
| `accepts(...types)` | `(...types: string) => string` | The best offered type for the `Accept` header (`q` values honoured), or `""` when the client accepts none. No `Accept` header means the first offered type wins. |
| `acceptsEncodings(...encodings)` / `acceptsCharsets(...charsets)` | `(...values: string) => string` | The best offered encoding for `Accept-Encoding` / charset for `Accept-Charset`, or `""` when none is acceptable. |
| `ips` | `string[]` | The trust-proxy-resolved address chain, client first (just `[ip]` without trust proxy). |
| `url` | `string` | `baseUrl` + path + query string, assembled. |
| `route` | `string` | The matched route pattern itself (for example `/users/:id`). |
| `app` | `HttpServer` | The app handling this request (`req.app.path()` is its mount path). |
| `range(size)` | `(size: f64) => RangeSpec[]` | Parses a `Range` header into `{ start, end }` pieces clamped to `size`; `[]` when absent or invalid. |
| `body` | `FetchBodyStream` | The streaming request body (dispatch happens at headers time): subscribe with `body.on("data"\|"end"\|"error", ...)`. Exclusive with the buffered readers below. |
| `text()` | `Promise<string>` | The body as text, resolving when the streamed body completes. Claims the body (one buffered reader wins; rejects after the stream engaged). |
| `json<T>()` | `Promise<T>` | The body parsed as JSON, typed as `T`, resolving on completion (validate untrusted input before relying on it). |
| `formData()` | `Promise<FormData>` | Parses a multipart or urlencoded body (cached after the first parse, or pre-parsed by `multipart()`); rejects on any other content type. |
| `file(name)` | `(name: string) => File` | The named multipart file part as a built-in `File` (`lastModified` 0). An absent part (or an incomplete body) reads as an empty `File` (`name === ""`). |

### The outgoing response (`HttpResponse`)

Resembles a one-way door: the **first** finishing operation wins, and later attempts to answer do not start a new response.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `status` | `status(code: f64): HttpResponse` | A status code | The response | Sets the status code. Chainable with `header` and friends. |
| `header` | `header(name: string, value: string): HttpResponse` | A header name and value | The response | Sets a response header. Chainable. |
| `cookie` | `cookie(name: string, value: string, options?): HttpResponse` | A cookie name/value; options `maxAge?` (seconds), `expires?` (epoch milliseconds as a number, or a date string passed through), `path?`, `domain?`, `secure?`, `httpOnly?`, `signed?`, `sameSite?` (a string literal `"strict"`/`"lax"`/`"none"` only) | The response | Appends a `Set-Cookie` header. Chainable. Values are percent-encoded; invalid names throw. `signed: true` requires a registered secret and throws synchronously without one. |
| `clearCookie` | `clearCookie(name: string, options?): HttpResponse` | A cookie name; optional cookie options | The response | Appends an *expired* cookie for that name (past expiry, `Max-Age=0`, `Path=/` by default) — the standard "delete this cookie" move. |
| `redirect` | `redirect(url: string, status?: f64): undefined` | Where to send them; optional status (302 default) | `undefined` | Answers with a redirect and the `Location` header. Terminal. |
| `text` | `text(text: string, status?: f64): undefined` | The body text; optional status | `undefined` | Sends a plain-text response. Terminal. |
| `json` | `json(payload?, status?: f64): undefined` | Any value (object/array literals are lowered natively); optional status | `undefined` | Sends the value as a JSON response. Terminal. |
| `send` | `send(payload?): undefined` | Text, bytes, an object, a number, or nothing | `undefined` | The flexible sender: text goes as `text/html`, a `Buffer` as `application/octet-stream`, objects/arrays/anything else as JSON, a lone number pins that status with an empty body, and no argument sends the buffered/empty body. Terminal. |
| `sendStatus` | `sendStatus(code: f64): undefined` | A status code | `undefined` | Sends the code with its reason phrase as a `text/plain` body. Terminal. |
| `jsonp` | `jsonp(payload, status?: f64): undefined` | A value; optional status | `undefined` | JSONP flavour: when the query carries `callback`, answers `callback(<json>);` as `text/javascript`; otherwise plain JSON. Terminal. |
| `statusMessage` | `statusMessage: string` | — | `string` (writable) | The reason phrase written on the status line instead of the default (`""` restores the default). Set it before sending. |
| `write` | `write(chunk: string \| Buffer): undefined` | A piece of text or bytes | `undefined` | Appends a chunk to a streamed (chunked) response. Finish with `end()`. |
| `flush` | `flush(): undefined` | — | `undefined` | Sends pending compression output while keeping a streamed response open. |
| `end` | `end(): undefined` | — | `undefined` | Finishes a chunked response started with `write()`. |
| `sendFile` | `sendFile(path: string): undefined` | A file path | `undefined` | Serves the file's bytes with a content type guessed from its ending (404 when missing). Terminal. |
| `set` | `set(field, value?)` / `set(headers: object \| Map)` | A header name/value, or a whole collection of headers | The response | Sets one or more headers, replacing existing values. Chainable. |
| `append` | `append(name: string, value: string): HttpResponse` | A header name and value | The response | Appends a header value (comma-joins when the header already exists). |
| `get` | `get(name: string): string` | A header name | `string` | The response header's current value, or `""` when missing. |
| `type` | `type(mime: string)` | A mime string or short ending like `"html"`/`"json"` | The response | Sets the `Content-Type` header. |
| `render` | `render(view: string, options?): undefined` | A view name; optional values | `undefined` | Renders a template from the configured `views` folder and sends it as `text/html`. Terminal. |
| `format` | `format(formats: { [mediaType: string]: () => undefined }): undefined` | An object mapping media types to handler functions | `undefined` | Runs the handler for the negotiated media type (the first entry, or a `default` entry), setting the `Content-Type` when unset. Terminal. |
| `download` | `download(path, filename?): undefined` | A file path; optional download name | `undefined` | Sends the file at `path` as an attachment download. Terminal. |
| `attach` | `attach(path): HttpResponse` | The file name for the attachment header | The response | Sets `Content-Disposition: attachment` for that name without sending a body. Chainable. |
| `links` | `links(obj): HttpResponse` | `{ rel: href }` pairs | The response | Appends `Link` header entries. Chainable. |
| `location` | `location(url): HttpResponse` | A URL | The response | Sets the `Location` header. Chainable. |
| `vary` | `vary(field): HttpResponse` | A field name (or `"*"`) | The response | Appends to the `Vary` header (duplicates ignored). Chainable. |
| `headersSent` | `headersSent: bool` | — | `bool` | Yes once the response head has been written (a finishing operation happened). |
| `locals` | `locals: object` (open bag) | — | the bag | Per-request template locals: a fresh bag for every request (`res.locals.user = ...`). Any property may be written/read; render merging is `app.locals` under `res.locals` under the render options. |

## `Router` and middleware

`new Router(options?)` is a mountable bundle of routes with the same verbs as the app — `get`/`post`/`put`/`delete`/`patch`/`head`/`options`/`all` — plus `use`/`use(prefix, …)`, `param(...)`, `route(path)` chains, and the mounting helpers `handle(req, res, next)`, `handler()`, and `mountMiddleware(path)`. Mount one with `app.use("/prefix", router)`, `app.use(router)`, or the middleware spellings `router.mountMiddleware("/prefix")` / `router.handler()`. Patterns follow the familiar web-framework style: `:name` captures one segment, `:name?` makes it optional, `*name` and `*` are wildcards, `:name(regex)` constrains a segment with a pattern, and `strict`/`caseSensitive` options tighten matching. A router also exposes `handle` (runs its stack against one request, calling `next()` when exhausted without an answer), `handler()` (the `app.use(router)` form, mounted at `"/"`), and `mountMiddleware(path)` (the `app.use("/api", router)` form). `router.route(path)` returns a chain whose verbs return the same `Route` object; `app.route(path)` returns a `RouteChain` instead — both chain one path's verbs fluently.

Provided middleware (install with `app.use(...)`; each runs before route handlers):

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `static` | `static(dir: string)` | A folder path | Middleware | Serves files from that folder, so `GET /logo.png` finds `logo.png` inside it. |
| `cors` | `cors(options?)` | Optional settings (`origin?`, `methods?`, `headers?`, `credentials?`, `maxAge?`) | Middleware | Stamps cross-origin permissions on responses and answers `OPTIONS` preflight requests by itself. |
| `bodyLimit` | `bodyLimit(n: f64)` | Maximum body size in bytes | Middleware | Rejects requests whose body exceeds the limit with 413, enforced during accumulation (the refusal lands mid-upload; buffered readers fail after it). |
| `cookieParser` | `cookieParser(secret?)` | An optional signing secret | Middleware | Fills `req.cookies`; with a secret, also verifies signed cookies into `req.signedCookies`. |
| `compression` | `compression(options?)` | Optional settings: `threshold` (minimum known body size; byte count or size string like `"1kb"`, default 1024), `chunkSize` (encoder scratch bytes, default 16384, minimum 64), `level` (gzip/deflate effort −1…9, default −1), `memLevel` (1…9, default 8), `strategy` (0…4, default 0), `windowBits` (8…15, default 15), `enforceEncoding` (`"identity"`/`"gzip"`/`"deflate"`/`"br"`, default `"identity"`; applies when the request sent no `Accept-Encoding`), `filter` (a synchronous `(req, res) => bool` gate replacing the default content-kind check), `brotli: { params }` (Brotli encoder parameter numbers; key `1` is quality, default 4) | Middleware | Negotiates `br`, `gzip` or `deflate` encoding for eligible responses (see Compressing responses below). Invalid option values throw at setup. There is no `compression.filter` export. |
| `json` (body parser) | `json(options?: { limit?, strict?, type? })` | Optional settings: size limit, `strict` (default true), content-type override | Middleware | Reads a JSON request body and puts the parsed value where downstream code reads it. Only for `application/json` (and any `*+json`) content types. |
| `urlencoded` | `urlencoded(options?: { limit?, extended?, type? })` | Optional settings: size limit, `extended` (default true), content-type override | Middleware | Reads a form-encoded (`name=value&…`) body and parses it for downstream code. |
| `text` | `text(options?: { limit?, type? })` | Optional settings: size limit, content-type override (default `text/plain`) | Middleware | Leaves the body as raw text for downstream readers. |
| `raw` | `raw(options?: { limit?, type? })` | Optional settings: size limit, content-type override (default `application/octet-stream`) | Middleware | Leaves the body as raw bytes for downstream readers. |
| `multipart` | `multipart(options?: { limit?, type? })` | Optional settings: size limit (default `"100kb"`), content-type override (default any `multipart/*`) | Middleware | Awaits the completed multipart body and caches its parse as a `FormData` on the request (text fields + file parts), read via `req.formData()` / `req.file(name)`. Collect-then-parse: the whole body is in memory. Over-limit answers 413 during accumulation; a missing boundary answers 400. |

### Compressing responses

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `compression` | `compression(options?): Middleware` | Optional settings (see the guide for defaults and filters) | Middleware | Use with `app.use(...)` to negotiate `br`, `gzip`, or `deflate` for eligible responses. |
| `HttpResponse.flush` | `flush(): undefined` | — | `undefined` | Sends pending encoder output after `write()` while keeping the response open. |

See the [compression chapter](/standard-library/13-network/02-server/04-middleware/01-compression) for compression defaults, filters, and streamed responses.

## DNS — finding a machine by name

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `lookup` | `lookup(hostname: string): Promise<string>` | A host name like `"example.com"` | `Promise<string>` | Resolves to the **first** IP address for that name. Rejects with an `Error` naming the hostname when it cannot. No options object, no callback form. |
| `lookupAll` | `lookupAll(hostname: string): Promise<string[]>` | A host name | `Promise<string[]>` | Resolves to **every** IP address the name has. Same one-argument, no-callback shape as `lookup`. |

## Raw sockets (since v0.2.1)

The raw-socket layer supports custom protocols without HTTP framing: bytes are transmitted exactly as supplied. Creating or connecting returns immediately; outcomes arrive as announcements. A package that shares one such connection across loops/workers wraps it in a [`SharedResource`](./concurrency.md); the runtime/package split of responsibilities for that case is documented there.

### TCP server and client

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `createTcpServer` | `createTcpServer(options?): TcpServer` | Optional settings: `threads` (`SO_REUSEPORT` handles on one shared loop — *not* threads; 1–64, other values throw), `maxConnections` (`0` = unlimited; over-cap accepts are closed silently), `idleTimeout` (ms; `0` = disabled), `maxWriteBuffer` (bytes; `0` = unbounded) | `TcpServer` | Builds a listening TCP server. |
| `TcpServer.listen` | `listen(port, callback?)` / `listen(port, host, callback?)` | A port (0 = pick one); optional host (the wildcard, or an IPv4/IPv6 literal) and ready-callback | `undefined` | Binds and starts accepting. Bind failures throw synchronously. |
| `TcpServer` announcements | `on("connection" \| "listening" \| "close" \| "error", listener)` | The name and a function | `undefined` | `"connection"` hands over each accepted `TcpSocket`; the others report lifecycle and failures. |
| `TcpServer.close` | `close(): undefined` | — | `undefined` | Stops listening **and** closes every live connection. |
| `TcpServer.listening` | `listening(): bool` | — | `bool` | Yes while bound. |
| `TcpServer.addressPort` | `addressPort(): u16` | — | `f64` | The bound port (resolves a `listen(0)`). |
| `TcpServer.connectionCount` | `connectionCount(): f64` | — | `f64` | Live accepted connections right now. |
| `connectTcp` | `connectTcp(options)` / `connectTcp(host, port, timeout?)` | A host + port, or an options object `{ host, port, timeout?, idleTimeout?, maxWriteBuffer? }`; `timeout` (the connect deadline) defaults to 10000 ms (`0` = the OS default) | `TcpSocket` (**not** a promise) | Starts connecting and returns the socket at once; outcomes arrive as events. Port 0 is rejected. Hosts may be IPv4/IPv6 literals (fast path) or hostnames (resolved via DNS, first result wins); invalid host/port values throw synchronously. |
| `new TcpSocket` | `new TcpSocket(host, port, timeout?)` | Host, port, optional timeout | `TcpSocket` | The constructor spelling of `connectTcp`. |
| `TcpSocket` announcements | `on("data" \| "end" \| "close" \| "drain" \| "connect" \| "error", listener)` | The name and a function | `undefined` | `"data"` delivers raw segments (text or `Buffer`, no framing), `"connect"` after connecting; `"error"` carries an `Error` whose message starts with a Node-style code. |
| `TcpSocket.write` | `write(chunk: string \| Buffer): bool` | Text or bytes | `bool` | Queues bytes to send. Answers `false` when queued bytes reach `maxWriteBuffer` (they are still queued — `false` means "slow down"), or when the socket is closed/ended (then nothing is queued). |
| `TcpSocket.end` | `end(data?): undefined` | Optional final bytes | `undefined` | Queues any last data, then half-closes the sending side. |
| `TcpSocket.close` | `close(): undefined` | — | `undefined` | Closes the socket. |
| `TcpSocket.pause` / `resume` | `pause(): undefined` / `resume(): undefined` | — | `undefined` | Stops/starts `"data"` announcements (flow control). |
| `TcpSocket.isPaused` / `isClosed` / `isConnected` | `(): bool` | — | `bool` | The three state questions. |
| `TcpSocket.setNoDelay` | `setNoDelay(enabled: bool): undefined` | Whether Nagle's algorithm is disabled | `undefined` | Turns TCP_NODELAY on (`true`) or off (`false`) for this socket. |
| `TcpSocket.bufferedBytes` | `bufferedBytes(): f64` | — | `f64` | Bytes queued but not yet written. |
| `TcpSocket.remoteAddress` / `localAddress` | `(): string` | — | `string` | `"ip:port"` for each end, or `""` before connecting. |
| `TcpSocket.remotePort` / `localPort` | `(): f64` | — | `f64` | The port numbers (`0` when not connected). |

### UDP (datagrams — fire-and-forget packets)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `createUdpSocket` | `createUdpSocket(type: "udp4" \| "udp6"): UdpSocket` | The address family (anything else throws) | `UdpSocket` | Builds a UDP socket. No multicast, no dual-stack, no `connect()`. |
| `UdpSocket.on` | `on("message", listener: (msg: Buffer, from: { address, port, family }) => undefined)` | The name and a function | `undefined` | Calls the function per incoming packet, with the sender's info. Other announcements: `"error"`, `"close"`, `"listening"`. |
| `UdpSocket.bind` | `bind(port)` / `bind(port, address)` / `bind(port, callback?)` | A port (0 = pick one); optional numeric IP literal or ready-callback | `undefined` | Binds the socket so it can receive. |
| `UdpSocket.send` | `send(data: string \| Buffer, port, address): undefined` | The packet, destination port and numeric address | `undefined` | Sends one packet and forgets it; send-time failures go to the `"error"` announcement. |
| `UdpSocket.address` | `address(): { address, port, family }` | — | `{ address: string, port: f64, family: string }` | The bound address (throws when not bound). `family` is `"IPv4"` or `"IPv6"`. |
| `UdpSocket.close` | `close(): undefined` | — | `undefined` | Closes the socket. |
| `UdpSocket.bound` | `bound(): bool` | — | `bool` | Yes while bound and open. |

### TLS over raw sockets

For custom secure protocols, on top of the same vendored OpenSSL that `fetch("https://…")` uses. Note the difference from the server options above: the raw-socket TLS entry points accept **inline PEM text** as well as file paths — but `createServer({ tls })` takes file paths only.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `connectTls` | `connectTls(options \| host, port?, options?): TlsSocket` | Connection options (below) or host/port | `TlsSocket` (**not** a promise) | Starts a secure connection. Invalid options or a missing TLS backend throw `TLSError` synchronously; handshake failures arrive via the `"error"` announcement. |
| `createTlsServer` | `createTlsServer(options?, handler?): TlsServer` | Server options; optional `handler(socket)` — the `"secureConnection"` listener | `TlsServer` | Builds a listening secure server. Configuration errors throw synchronously. |
| `TlsOptions` | `host`, `port` (default 443), `servername`, `ca`/`cert`/`key`/`keyPassphrase` (PEM **paths or inline PEM**), `rejectUnauthorized` (default `true`), `checkServerIdentity`, `minProtocol` (default `"TLSv1.2"`), `maxProtocol` (default `"TLSv1.3"`), `alpnProtocols`, `ciphers`, `maxSendFragment`, `handshakeTimeoutMs` (default 10000), `maxHandshakesPerSecond` (default 50), `maxConcurrentHandshakes` (default 128), `allowHalfOpen`, `readable`, `writable` | — | — | Every knob the raw TLS entry points understand. |
| `TlsSocket` | mirrors `TcpSocket`: `write`/`end`/`close`/`destroy`/`pause`/`resume`/`setTimeout(ms, callback?)`/`setNoDelay(enabled)`/`setKeepAlive(enabled, delayMs?)`, `connect(port, host?)`; announcements `"data"`, `"end"`, `"close"`, `"connect"`, `"error"`, `"timeout"`, plus `"secureConnect"`; properties `connecting`/`destroyed`/`readable`/`readableEnded`/`writable`/`writableEnded`/`remoteAddress`/`remotePort`/`localAddress`/`localPort`/`bytesRead`/`bytesWritten` | — | — | The secure sibling of `TcpSocket`, plus: `authorized()` (peer verified *and* hostname check passed), `encrypted()` (handshake done), `alpnProtocol()`, `servername()`, `getProtocol()` (`"TLSv1.2"`/`"TLSv1.3"`/`""`), `getCipher()` (`{ name, version, standardName }`), `getPeerCertificate(raw?)` (`{ subject, issuer, serialNumber, fingerprint, notBefore, notAfter, pem? }`), `setMaxSendFragment(n)` / `getMaxSendFragment()` (256–65536). Differences from `TcpSocket`: writing before `"secureConnect"` is dropped with an `ERR_TLS_NOT_CONNECTED` error; `bytesRead()` counts ciphertext, `bytesWritten()` plaintext. |
| `TlsServer` | announcements `"secureConnection"` (a `TlsSocket`), `"error"`, `"close"`; `listen(port, callback?)` / `listen(port, host, callback?)`; `close(callback?)`; `addressPort()` | — | — | The secure listening server: one certificate/key per server, no SNI callback, no session resumption, no client-certificate requests, no OCSP. |
| `TLSError` | (the error type of every TLS failure) | — | — | Its `name` is `"TLSError"`; the machine-readable code travels inside the message, like `[CERT_UNTRUSTED] …` or `[ERR_TLS_HANDSHAKE_TIMEOUT] …`. |

Behavior details: [network guide](/standard-library/13-network)
