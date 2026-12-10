---
title: "WebSocket"
---
## Definition

HTTP exchanges one request and one response, then closes. A **WebSocket** connection remains open after the initial handshake: either side may send at any moment until the connection is closed. That property — persistence — is the reason WebSockets exist: chat, live dashboards, multiplayer games, collaborative editors, and push notifications all require the server to send without a preceding request.

CP3 provides both ends of such a connection from `std/network`:

- **`new WebSocket(url, ...)`** — the client end: connects over `ws://` (plain) or `wss://` (TLS).
- **`new WebSocketServer({...})`** — the listening end: accepts connections and provides live sockets.

One class serves both directions. A constructed socket initiates a connection; a socket delivered by a server's `"connection"` event is already open and carries the identical surface (send methods, events, properties, constants).

## Contents of this section

1. [The client](./01-the-client.md) — connecting, the ready-state machine, options, and client-only events
2. [The server](./02-the-server.md) — accepting connections, the upgrade request, entry control, broadcasting
3. [Messages, frames, and pings](./03-messages-frames-and-pings.md) — wire behavior, text versus binary delivery, ping/pong discipline, and compression behavior in current builds

(The server-shaped summary is in the [server section's WebSocket page](../02-server/08-websockets-on-the-server.md), a shorter treatment of page 2.)

## The governing rule

**Do not send before the connection is open.** `send`/`ping`/`pong` called while the socket is not OPEN **throw** (catchable). The required idiom is:

```ts
const ws = new WebSocket("ws://127.0.0.1:9000/");
ws.on("open", () => {
  ws.send("hello");   // safe: the connection is open
});
```

The remaining material on these pages elaborates that rule, the events that report connection state, and the documented limits of the current build.
