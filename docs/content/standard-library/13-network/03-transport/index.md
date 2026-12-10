---
title: "Transport"
---
## Definition

`fetch` and `createServer` implement complete HTTP exchanges: a request and a response with defined structure. Certain programs require a lower level of abstraction:

- Exchange of raw bytes in a custom format with another machine → **TCP**.
- Transmission of individual packets without acknowledgment → **UDP**.
- Either of the above over verified encryption → **TLS**.
- Resolution of host names to numeric addresses by the application itself → **DNS**.

That lower layer is called **transport**: byte carriage below any HTTP semantics.

## When to use transport directly

Transport is appropriate when **any** of the following conditions holds:

1. The protocol is not HTTP (for example, a game protocol, a device protocol, or a custom binary format).
2. Message boundaries defined by the application are required over a byte stream (TCP delivers chunks; the application frames them).
3. Datagram semantics are required: low delay in preference to delivery guarantees (live telemetry, discovery exchanges).
4. TLS is required as a socket property for a non-HTTP protocol (raw TLS sockets), or certificate options are required that `fetch` does not expose.

Conversely, the HTTP layers should be retained when the protocol is HTTP, which is the common case. HTTP provides routing, headers, status codes, and tooling; operating below it requires reimplementing all of them. Dropping to raw sockets for an HTTP-shaped problem leads to framing defects. The test is operational: if the protocol can be expressed as method + address + headers + body, it is HTTP and belongs at the layers above.

## Contents of this section

1. [TCP](./01-tcp/index.md) — the reliable byte stream: client, server, options, back-pressure
2. [UDP](./02-udp/index.md) — datagrams: bind, send, receive, and the 64 KiB limit
3. [TLS](./03-tls/index.md) — encrypted transport: trust, certificates, fail-closed behavior, every option
4. [DNS](./04-dns/index.md) — `lookup` and `lookupAll`: name-to-address resolution

## Allocation of responsibility

Raw transports assign semantic responsibility to the application: chunk boundaries (TCP), packet loss (UDP), certificate decisions (TLS), and replay/resumption (all protocols). The pages in this section state precisely where each responsibility resides, because the guarantee that "the library handled it at the HTTP layer" ceases to hold below that layer.

Next: [TCP](./01-tcp/index.md).
