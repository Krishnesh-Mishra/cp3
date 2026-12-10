---
title: "TLS client and server"
---
## Definition

A **TLS socket** is a TCP socket (the connection type defined in the TCP pages) with TLS applied: bytes written are transmitted encrypted, and bytes received are decrypted before the `"data"` handler observes them — *and only after the handshake completes and verification passes* (unless verification was explicitly disabled). Construction-time errors (invalid options, missing files) throw immediately; handshake-time failures arrive as `"error"` events. That division — construction errors throw, handshake errors are events — governs this entire page.

## Client: `connectTls(...)`

```ts
import console from "std/console";
import { connectTls } from "std/network";

const socket = connectTls({ host: "example.com", port: 443 });
socket.on("secureConnect", () => socket.write("hello"));
socket.on("data", (chunk) => console.log(chunk));
socket.on("error", (err) => console.log(err.message));   // TLSError: [CERT_UNTRUSTED] ...
```

Spellings: `connectTls(options)`, `connectTls(host, port?, extra?)`, or wrap an existing connection with `new TlsSocket(tcpSocket, options?)` (adopts the TCP socket's transport; do not use the TCP handle afterwards).

- Like `connectTcp`, the socket returns **immediately** (not a promise). Invalid options and unavailable backends throw synchronously; handshake/verification failures arrive on `"error"`.
- **`"secureConnect"`** fires once the handshake completes and verification passes; `"connect"` fires with it. **Write only after `"secureConnect"`:** writes attempted before it are *dropped* and emit `"error"` (`ERR_TLS_NOT_CONNECTED`) — a deliberate deviation from TCP's queue-then-flush, because plaintext must never leak ahead of the lockbox if the handshake is about to fail. (Common pitfall: buffering encrypted-app writes pre-handshake is exactly the unsafe thing TLS exists to prevent.)

## Server: `createTlsServer(options?, handler?)`

```ts
import { createTlsServer } from "std/network";

const server = createTlsServer(
  { cert: "cert.pem", key: "key.pem" },
  (socket) => {
    socket.on("data", (chunk) => socket.write(chunk));
  },
);
server.listen(8443, () => console.log("tls listening"));
```

- The optional handler is the `"secureConnection"` listener (also reachable via `server.on("secureConnection", ...)`).
- Configuration errors (missing/unreadable cert/key, protocol floor violations, fragment limits, negative limits, server without cert/key) throw a `TLSError` **synchronously** at construction.
- **Handshake rate limiting** applies per server (`maxHandshakesPerSecond` token bucket + `maxConcurrentHandshakes` cap from page 1): abusive handshake floods die as rate-limited socket errors instead of eating the process.
- `TlsServer` surface: `on("secureConnection" | "error" | "close", ...)`, `listen(port, callback?)` / `listen(port, host, callback?)` (IP-literal hosts), `close(callback?)` (stop accepting, destroy in-flight handshakes; established sockets remain your responsibility), `addressPort()`.

## The socket surface (TCP parity + TLS additions)

`TlsSocket` mirrors `TcpSocket` member for member — `write` (boolean back-pressure per the TCP page's contract), `end(data?)`, `destroy()` / `destroy(err)`, `close()`, `pause()` / `resume()`, `setTimeout(ms, callback?)`, `setNoDelay(bool)`, `setKeepAlive(bool, delayMs?)`, `connect(port, host?)`, and the state reads (`connecting`, `destroyed`, `readable`, `readableEnded`, `writable`, `writableEnded`, `remoteAddress()`, `remotePort()`, `localAddress()`, `localPort()`, `bytesRead()`/`bytesWritten()` — note: `bytesRead()` counts **ciphertext** bytes received, `bytesWritten()` counts **plaintext** bytes handed to `write`; they are deliberately not on the same side of the engine, so do not subtract one from the other). Events: `"data"`, `"end"`, `"close"`, `"connect"`, `"secureConnect"`, `"error"`, `"timeout"` (from `setTimeout`'s idle timer).

TLS-only additions:

- `authorized()` — verification **and** hostname check both passed.
- `encrypted()` — this socket is TLS-encrypted (true once the engine is live).
- `alpnProtocol()` / `servername()` / `getProtocol()` — the negotiated application protocol, the identity name in play, and the TLS version string.
- `getCipher()` → `{ name, version, standardName }` — the negotiated cipher suite.
- `getPeerCertificate(raw?)` → `{ subject, issuer, serialNumber, fingerprint, notBefore, notAfter, pem? }` — the leaf certificate (SHA-256 fingerprint, colon-separated upper-case hex). Throws before `secureConnect` (`ERR_TLS_NO_PEER_CERTIFICATE`).
- `setMaxSendFragment(n)` / `getMaxSendFragment()` — fragment size (applied to the *next* connection when set after a handshake completes).

One certificate/key per `TlsServer` (no per-SNI selection callback), no session resumption/tickets, no OCSP stapling — deliberate limits of the current engine; multi-tenant SNI hosting is a future surface, not a hidden option.

## Errors: the `TLSError` card

Every TLS failure is delivered as a **`TLSError`** — an `Error` whose `name` is `"TLSError"` and whose message carries the machine code as `[CODE] text` (for example `TLSError: [CERT_UNTRUSTED] ...`; print `err.message` / the error's string form to see it). Thrown from factories for construction problems; passed to `"error"` listeners for handshake/runtime problems. The codes:

| Code | Means |
| --- | --- |
| `CERT_UNTRUSTED` | Certificate chain/name did not verify (verification on, always, unless you disabled it). |
| `ERR_TLS_HANDSHAKE_TIMEOUT` | Handshake exceeded `handshakeTimeoutMs`. |
| `ERR_TLS_HANDSHAKE_RATE_LIMITED` | Per-server handshake limiter refused it. |
| `ERR_TLS_HANDSHAKE_FAILED` | Generic handshake/protocol failure. |
| `ERR_TLS_PROTOCOL_TOO_OLD` | Peer negotiated below the TLS 1.2 floor. |
| `ERR_TLS_NO_PEER_CERTIFICATE` | Asked for the peer cert too early (before `secureConnect`). |
| `ERR_TLS_NOT_CONNECTED` | Wrote before `secureConnect`. |
| `ERR_TLS_SOCKET_DESTROYED` | Used after destroy. |
| `ERR_TLS_INVALID_OPTIONS` | Bad configuration (construction throw). |
| `ERR_TLS_BACKEND_UNAVAILABLE` | No TLS backend linked — fail-closed, never plaintext. |

## Which TLS door when?

- **HTTPS fetch** → `fetch("https://...")` (defaults: verify, embedded bundle, 1.2 floor; per-request `tls` subset on page 1).
- **HTTPS server** → `createServer({ tls })` / `tls({...})` (file paths, refused `ca`).
- **WSS** → `new WebSocket("wss://...")` / `new WebSocketServer({ tls })` (same rules as their plain twins, plus the lockbox).
- **Custom protocol over TLS** → `connectTls` / `createTlsServer` (full option struct, per-socket control).
- **Wrap an existing TCP connection** → `new TlsSocket(tcpSocket, options)`.

Rule of thumb: if your protocol is HTTP-shaped, stay at the higher doors (subsets). Drop to raw TLS sockets only when the protocol itself needs the lockbox around non-HTTP bytes, or you need options (ALPN lists, fragment sizes, rate limits) the subsets do not expose.

## The memory-BIO pump

Underneath, libuv owns the socket fds while the TLS engine works from memory buffers (BIO pairs): ciphertext shuttles socket→engine, plaintext engine→handler, and `write` shuttles plaintext→engine→ciphertext→socket. The pump is why CP3 can share one loop between fetch, servers, WebSockets, and raw TLS sockets without fd ownership fights — and why `bytesRead`/`bytesWritten` count different sides. It also explains `"secureConnect"` gating: no plaintext is released to handlers until the handshake state machine reaches completeness *and* verification succeeds; a failed verify destroys the socket even if the handshake technically completed — no partial trust.

## Common pitfalls

1. **Writing before `"secureConnect"`.** Dropped + error (`ERR_TLS_NOT_CONNECTED`). Wait for the event.
2. **Catching construction throws in the `"error"` handler.** Build errors throw at the factory; handshake errors event. Handle both places.
3. **Inline PEM cert/key on server surfaces.** File paths (backends load via files).
4. **`rejectUnauthorized: false` to silence a local test, shipped.** Any-certificate acceptance. Scope it to tests.
5. **Subtracting `bytesRead` from `bytesWritten`.` Ciphertext vs plaintext — incomparable sides.
6. **Expecting SNI multi-cert hosting / session resumption.** Single cert per server; no tickets. Design accordingly.

## Next step

[DNS](../04-dns/index.md) — turning names into addresses, by hand when you need to.
