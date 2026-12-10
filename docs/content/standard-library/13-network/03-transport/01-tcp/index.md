---
title: "TCP"
---
## Definition

**TCP** (Transmission Control Protocol) establishes a connection between two programs over which bytes are delivered in order and without loss, or the connection fails with an error. TCP provides no message structure above the byte stream: no headers, no status codes, and no message boundaries.

The reliability guarantees are:

1. **Ordered:** byte 100 arrives after byte 99, always.
2. **Complete:** every byte arrives, or the connection terminates with an error; silent gaps do not occur.
3. **Bidirectional:** both ends read and write independently.

TCP does **not** provide message **framing**. If one side writes `"hello"` and `"world"`, the other side may receive one chunk (`"helloworld"`), two chunks, or any other split (chunk sizes follow network packet sizes, with reads up to 64 KiB). The application protocol must therefore define its own boundaries — length prefixes, delimiters, or fixed-size headers — because TCP does not.

## Components

- **`createTcpServer(options?)`** — a listener. Accepted connections arrive as `"connection"` events carrying a `TcpSocket`.
- **`connectTcp(...)`** — initiates an outbound connection and returns a `TcpSocket` immediately (not a promise; outcomes arrive as events).
- **`TcpSocket`** — one endpoint of one connection: write to it, read `"data"` chunks from it, end it or destroy it.
- **`new TcpSocket(host, port, timeout?)`** — the class spelling of connecting; behavior is identical to `connectTcp(host, port, timeout?)`.

## Contents of this sub-section

1. [TCP client](./01-tcp-client.md) — dialing, sending, reading chunks, framing your own messages
2. [TCP server](./02-tcp-server.md) — listening, accepting, connection lifecycle
3. [Socket options and back-pressure](./03-socket-options.md) — every option, the `threads`/SO_REUSEPORT truth, and flow control

Next: [the TCP client](./01-tcp-client.md).
