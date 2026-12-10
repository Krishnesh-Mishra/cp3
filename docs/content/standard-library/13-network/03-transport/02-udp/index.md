---
title: "UDP"
---
## Definition

**UDP** (User Datagram Protocol) operates without a connection or handshake. Data is sent as discrete packets (datagrams) addressed to a destination. Each datagram arrives whole or not at all; datagrams may arrive out of order, duplicated, or not at all. In exchange for the absence of delivery guarantees, UDP provides minimal delay, minimal overhead, and natural single-message semantics.

The contrast with TCP is structural: TCP delivers a byte stream in order (message framing is the application's responsibility); UDP delivers sealed datagrams as they arrive (a datagram is never split, but some datagrams may never arrive).

## Components

- **`createUdpSocket("udp4" | "udp6")`** — creates one socket in the specified address family. Any other value throws. The family determines which address literals the socket may bind to and send to (an IPv4 socket cannot send to an IPv6 literal).
- **`socket.bind(port[, address][, callback])`** — registers a port for reception (the family wildcard address by default; port `0` requests an ephemeral port assigned by the operating system).
- **`socket.send(data, port, address)`** — sends one datagram. Transmission is fire-and-forget (no acknowledgment is awaited).
- **`"message"` events** — `(msg, from)` for each arriving datagram: an owning `Buffer` plus `{ address, port, family }`.

## Complete example

```ts
import console from "std/console";
import { createUdpSocket } from "std/network";

const sock = createUdpSocket("udp4");
sock.on("message", (msg, from) => {
  console.log("datagram from " + from.address + ":" + from.port + " (" + from.family + ")");
  console.log(msg.toString());
});
sock.on("listening", () => {
  const port = sock.address().port;
  sock.send("ping", port, "127.0.0.1");
});
sock.bind(0);
```

(The loopback self-send is the exact shape used by the test suite: bind an ephemeral port, obtain the assigned port from `"listening"` and `address()`, and send to the local address. In production use, the destination address is that of the communicating peer.)

## Contents of this sub-section

1. [Send, receive, and bind](./01-send-receive-and-bind.md) — every method, the address rules, the 64 KiB truncation limit, and the operations UDP does not provide

Next: [inside UDP](./01-send-receive-and-bind.md).
