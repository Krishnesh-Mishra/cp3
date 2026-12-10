---
title: "TLS options"
---
## Definition

Every TLS door in CP3 is configured by an options object. There is **one full struct** (used by the raw sockets) and **two smaller subsets** (the `tls({...})` factory for HTTP/WebSocket *servers*, and the per-request `tls` inside fetch options). Mixing the three is where errors creep in — so this page teaches the full struct field by field, then states exactly which subset each surface reads. The spellings differ in precisely one place (`passphrase` vs `keyPassphrase`); that difference is called out where it lives.

## The full struct: raw-socket options (`connectTls` / `createTlsServer` / `new TlsSocket`)

```ts
const client = connectTls({
  host: "example.com", port: 443,
  servername: "example.com",
  // ca, cert, key, keyPassphrase, rejectUnauthorized, checkServerIdentity,
  // minProtocol, maxProtocol, alpnProtocols, ciphers, maxSendFragment,
  // handshakeTimeoutMs, maxHandshakesPerSecond, maxConcurrentHandshakes,
  // allowHalfOpen, readable, writable
});
```

### Identity and verification

- **`host`** (string) — whom to dial (client). Acts as the default SNI/identity name. Servers ignore it.
- **`port`** (number, default **443**) — the door. Client: dial port. Server: listen port (the `listen()` call also takes ports; this field is the struct-side mirror).
- **`servername`** (string, `""` = use `host`) — the SNI name sent at handshake and checked against the certificate. Set it when dialing by IP address to a named site. For IP-literal dials with no explicit `servername`, SNI is skipped and the certificate is checked against its IP entries instead — deliberate, since SNI is a DNS-name extension.
- **`ca`** (string) — extra trust anchors for verifying the peer: a PEM bundle **file path or inline PEM text** (the loader tries the file first, then parses inline). Additive on top of the embedded Mozilla bundle + OS store (section index). For `fetch`'s `tls.ca` the same loader applies.
- **`cert` / `key`** (strings) — *your* identity as a server: PEM **file paths**, loaded at context creation (the backend uses file loaders). A server without both is refused at construction (`ERR_TLS_INVALID_OPTIONS`). Note the mTLS honesty box: the HTTP server surface refuses `ca`-based client-certificate requests today (config page), and presenting client certificates from raw client sockets is not wired in the current engine either — `cert`/`key` are server-identity fields in practice.
- **`keyPassphrase`** (string) — passphrase for an encrypted `key`. **Honest status on raw sockets:** the value is stored in options, but the current OpenSSL engine sets no password callback for it, so encrypted keys are not reliably loadable through raw sockets today — ship unencrypted keys with tight file permissions there. (The HTTP server surface's `passphrase` spelling *is* forwarded to its TLS stack; see the factory subset below. Two spellings, two fates — the one asymmetry on this page.)
- **`rejectUnauthorized`** (boolean, default **`true`**) — verify the peer's certificate chain. `false` accepts any chain (and, on the fetch path, also disables the identity check). This is a loaded risk reserved for private-CA debugging; the default stays on.
- **`checkServerIdentity`** (boolean, default **`true`**) — additionally verify the certificate's name matches the dialed identity. Chain-trusted-but-wrong-name certificates fail here.

### Protocol negotiation

- **`minProtocol`** (string, default **`"TLSv1.2"`**) — the floor. Only `TLSv1.2` and above are accepted: lower values (including `TLSv1.0`/`TLSv1.1`) are refused at construction, and a peer negotiating below the floor fails with a protocol-too-old style error. Accepted spellings in validation include the `TLSv1.2`/`TLSv1.3` forms.
- **`maxProtocol`** (string, default **`"TLSv1.3"`**) — the ceiling, validated for sanity (at least the 1.2 floor, not below `minProtocol`). The engine's negotiation ceiling is TLS 1.3.
- **`alpnProtocols`** (string array) — application protocols to announce/offer at handshake (1–255 bytes each; empty or oversize ids are refused). The negotiated pick reads back via `socket.alpnProtocol()`.
- **`ciphers`** (string array) — cipher-suite allow-list in OpenSSL cipher-string form (empty entries ignored). Advanced tuning; leave unset unless your peer matrix demands it.
- **`maxSendFragment`** (number, default **16384**, valid **256…65536**) — largest plaintext chunk written per TLS record. Smaller fragments = more records (more overhead, finer flush granularity); larger = fewer. `setMaxSendFragment()` after the handshake stores the value for the next connection rather than applying it live.

### Handshake policy (server-side limits)

- **`handshakeTimeoutMs`** (number, default **10000**) — how long a handshake may take before the socket dies with `[ERR_TLS_HANDSHAKE_TIMEOUT]`. `0` means "server default" (the same 10 s), **never infinite**.
- **`maxHandshakesPerSecond`** (number, default **50**) — per-server token-bucket rate limit on new handshakes. Excess attempts die with `[ERR_TLS_HANDSHAKE_RATE_LIMITED]`. `0` = unlimited (not recommended on public listeners — handshake CPU-DoS is real).
- **`maxConcurrentHandshakes`** (number, default **128**) — in-flight handshake cap; excess sockets are destroyed.

### Socket behavior (TCP-parity options)

- **`allowHalfOpen`** (boolean, default `false`) — whether the socket stays writable after the peer half-closes (mirrors the net-socket meaning).
- **`readable` / `writable`** (booleans, defaults `true`) — initial direction enables, mirroring the net-socket options.

Validation summary (all throw `TLSError` with `ERR_TLS_INVALID_OPTIONS` at construction): protocol floor/ordering violations, `maxSendFragment` out of range, negative timeout/limits, server without `cert`/`key`, malformed ALPN ids. Handshake and verification failures are **not** construction throws — they arrive as socket `"error"` events (next page).

## The factory subset: `tls({...})` for HTTP and WebSocket servers

```ts
import { tls, createServer } from "std/network";

const creds = tls({ cert: "cert.pem", key: "key.pem", minProtocol: "TLSv1.2" });
const app = createServer({ tls: creds });
```

- **Keys (complete list):** `cert`, `key`, `ca`, `passphrase`, `minProtocol` — all strings, all optional at the factory (cert/key become required when the server is built). Unknown keys are compile errors; `minProtocol` literals outside `"TLSv1.2"`/`"TLSv1.3"` (and short `"1.2"`/`"1.3"`) are compile errors.
- **Note the spelling:** `passphrase` here (not `keyPassphrase`) — and on the HTTP server surface this value *is* forwarded to the TLS stack for encrypted keys. One asymmetry, kept honest above.
- **`cert`/`key` are PEM file paths.** Inline PEM text is rejected for HTTP/WSS servers (files must exist and carry PEM markers; checked at construction).
- **`ca` on this surface is refused at server construction** (`[ERR_TLS_INVALID_OPTIONS] tls.ca (client-cert mTLS) is not supported in v0.2`). Do not set it expecting client-certificate requests from HTTP/WSS servers.
- The same factory value (or an inline object with the same keys) feeds `new WebSocketServer({ port, tls })` under the same file-paths rule.

## The fetch subset: per-request `tls` inside fetch options

```ts
await fetch("https://127.0.0.1:8443/", {
  tls: { rejectUnauthorized: false, servername: "internal.example", ca: "corp-ca.pem" },
});
```

- **Keys (complete list):** `rejectUnauthorized` (default true), `servername`, `ca` — exactly the [fetch options page](../../01-fetch/02-request-options.md) framing. The `ca` here uses the raw loader (file path or inline PEM text) and is *additive* trust, unlike the server factory's refused `ca`. `rejectUnauthorized: false` also disables the hostname identity check on this path.
- Everything else (embedded bundle, `SSL_CERT_FILE`, floor) matches the [section index](./index.md) defaults.

## Which subset when (decision table)

| You are building | Spelling | cert/key form | ca | passphrase |
| --- | --- | --- | --- | --- |
| HTTPS server (`createServer`) | `tls` config key / `tls({...})` | file paths only | **refused** (v0.2) | `passphrase` (wired) |
| WSS server (`WebSocketServer`) | `tls` option / `tls({...})` | file paths only | as factory | `passphrase` |
| HTTPS client (`fetch`) | `tls` inside fetch init | n/a (no client-certificate option) | file path or PEM text | n/a |
| Raw TLS client (`connectTls`) | full struct | client cert files where demanded | file path or PEM text | `keyPassphrase` (stored; engine callback absent) |
| Raw TLS server (`createTlsServer`) | full struct | file paths | file path or PEM text | `keyPassphrase` (same caveat) |

## Verification order

At context creation the trust anchors assemble as: OS default verify paths (additive, when the OS provides them) → operator `SSL_CERT_FILE` override *or* the embedded Mozilla bundle (override replaces embedded when it loads; embedded is the fallback; zero anchors total is a backend failure outright) → your `ca` additions. Hostname verification then follows the SNI/identity target. Knowing the order explains the two classic surprises: "my `SSL_CERT_FILE` replaced the public bundle" (by design — it *replaces*, it does not add) and "my private CA alone did not help until I also fixed the hostname" (chain and name are separate checks, both required).

## Common pitfalls

1. **Mixing subsets.** `keyPassphrase` in `tls({...})` (wrong spelling — unknown key), or `passphrase` in raw options. Match the surface.
2. **Inline PEM for server cert/key.** File paths on every server surface.
3. **`ca` on `createServer({tls})` expecting mTLS.** Refused (v0.2); raw sockets are the mTLS-shaped path.
4. **`rejectUnauthorized: false` left on in production.** Accepts any certificate. Debugging aid only.
5. **`minProtocol: "TLSv1"` / `"SSLv3"`.** Refused; the floor is 1.2.
6. **Encrypted keys on raw sockets expecting passphrase magic.** Store unencrypted keys with tight permissions there (see `keyPassphrase` caveat); the HTTP surface forwards `passphrase` properly.
7. **Trailing-slash/path confusion in file paths.** They are filesystem paths, resolved like any file path in your program.

## Next step

[TLS client and server](./02-tls-client-and-server.md) — the sockets themselves, events, and error shapes.
