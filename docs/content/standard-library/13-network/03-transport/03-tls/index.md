---
title: "TLS"
---
## Definition

**TLS** (Transport Layer Security) provides an encrypted and authenticated channel over a TCP connection. Plain TCP transmits bytes readable by any party on the path. TLS encrypts the stream (passive observers see ciphertext), verifies the peer's identity (the peer is the machine its certificate names), and detects tampering (altered bytes fail verification). The surfaces `https://`, `wss://`, `createServer({ tls })`, `connectTls`, and `createTlsServer` all apply the same protocol at different endpoints.

Three concepts organize this section:

1. **Certificates** — identity credentials. A server proves its identity with a certificate signed by a trusted **CA** (certificate authority: an organization trusted by browsers and operating systems).
2. **Verification** — the receiving side checks the credential: the chain terminates at a trusted CA, the name matches the intended peer, and the certificate is within its validity period. CP3 performs verification **by default on every TLS surface**, without exception.
3. **Fail-closed behavior** — if any component of the TLS configuration cannot be built or verified (no backend linked, missing files, untrusted certificate), the operation fails with an error. No silent downgrade to plaintext occurs under any circumstance.

## Terminology

- **Handshake** — the initial negotiation in which both sides agree on keys and methods, and certificates are presented and verified. No application data flows until it completes.
- **SNI / servername** — the name a client announces during the handshake so that a server holding multiple certificates can select the correct one.
- **ALPN** — the mechanism by which both sides announce which application protocol will be spoken inside the encrypted channel (for example `"http/1.1"` or `"h2"`).
- **PEM** — the text encoding used for certificates and keys (`-----BEGIN CERTIFICATE-----` blocks). CP3's server surfaces require PEM **files**; raw client sockets additionally accept inline PEM for trust anchors (page 2 distinguishes the cases precisely).
- **Trust store / CA bundle** — the list of certificate authorities trusted by default.

## Trust defaults (the same everywhere in CP3)

- The server certificate chain is verified against an **embedded Mozilla CA bundle** (no runtime filesystem dependency for public CAs), plus any OS default store the backend can load.
- **Operator override:** set `SSL_CERT_FILE=/path/to/bundle.pem` before launching to *replace* the embedded bundle with your own (corporate/private PKI). If the override does not load, verification falls back to the embedded bundle.
- **Hostname check:** the certificate's name must match the identity you dialed (SNI name, defaulting to the host). IP-literal peers are checked against IP name entries in the certificate instead.
- **Protocol floor:** TLS 1.2 minimum. Lower floors are refused at construction (`ERR_TLS_INVALID_OPTIONS`); a peer negotiating lower fails the handshake.
- **Backend absence fails closed:** on a build without the TLS backend linked, TLS entry points throw `ERR_TLS_BACKEND_UNAVAILABLE` rather than degrading to plaintext.

## Contents of this sub-section

1. [TLS options](./01-tls-options.md) — every field of the raw options struct, the `tls({...})` factory subset, the fetch subset, and the HTTP/WSS server subset — and where they differ
2. [TLS client and server](./02-tls-client-and-server.md) — `connectTls`/`createTlsServer`/`TlsSocket`, events, error shapes, and when to use raw TLS vs `https`/`wss`

Next: [every TLS option](./01-tls-options.md).
