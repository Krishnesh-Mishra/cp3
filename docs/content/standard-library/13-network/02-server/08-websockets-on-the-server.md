---
title: "WebSockets on the server"
---
## Definition

An HTTP request is one question, one answer, door closed. A **WebSocket** request starts the same way — a visitor asks to upgrade the conversation — but on acceptance the door *stays open*: both sides can speak at any moment until someone hangs up. That is the right shape for chats, live dashboards, game state, and anything where the server must speak *first* sometimes.

On the server side you do not handle upgrades by hand. You construct a listener:

```ts
import { WebSocketServer } from "std/network";

const wss = new WebSocketServer({ port: 48103 });
wss.on("connection", (ws) => {
  ws.on("message", (message) => {
    ws.send("echo:" + message);
  });
});
```

The listener binds its port **during construction**. Each accepted visitor arrives once, as a `connection` event carrying a live socket (`ws`) — ready to `send`, with the same events and methods as the client side. This page covers the server half: options, the connection request, subprotocol negotiation, guarding the upgrade, and lifecycle. The [WebSocket section](../04-websocket/index.md) teaches the socket itself in depth; this page is the server-shaped summary so server readers are not forced to context-switch.

## The options object (every key)

`new WebSocketServer({...})` takes one options object:

| Key | Default | Meaning |
| --- | --- | --- |
| `port` | — (required) | Listening port. `0` asks the OS for a free port; read it back with `wss.port()`. |
| `path` | `"*"` | Which upgrade addresses this listener accepts (everywhere by default). |
| `host` | all interfaces | Bind address (IP literal or hostname). Empty means everywhere. |
| `tls` | — | TLS options (inline object or a `tls({...})` value; `cert`/`key` are PEM **file paths**). Without it, plain `ws://`. See the [TLS section](../03-transport/03-tls/index.md) for the file-paths-only rule on this surface. |
| `protocols` | — | Subprotocol allow-list (`string[]`). Negotiation picks the first **client-offered** protocol present in this list. |
| `maxPayload` | `16 MiB` | Largest inbound message in bytes. Bigger messages are never delivered; the connection is closed instead (clients observe an abrupt 1006). |
| `perMessageDeflate` | — (disabled) | `true`, or per-message-deflate options (see the honesty box in the WebSocket section — offer-side compression is negotiated, transport passes bytes through in current builds). |
| `verifyClient` | — (accept all) | Upgrade gate `(info) => boolean` (below). |
| `handleProtocols` | — | Subprotocol picker `(protocols, req) => string` (below); overrides the allow-list logic. |
| `backlog` | — | Accepted for spelling compatibility and **ignored** (no backlog parameter exists underneath). |
| `clientTracking` | `true` | When `false`, `wss.clients()` always returns empty; connection delivery is unaffected. |

## The connection event and its request

```ts
wss.on("connection", (ws, req) => {
  console.log(req.method);                        // "GET" (the upgrade verb)
  console.log(req.path);                          // address without the query string
  console.log(req.query.get("room"));             // ?room=lobby
  console.log(req.headers.get("sec-websocket-version"));
  console.log(req.protocol);                      // "ws" (or "wss" over TLS)
  console.log(req.ip);                            // who knocked
});
```

The optional second argument is the captured upgrade request, shaped like an HTTP `req`: `method`, `path`, `originalUrl` (full address with query), `query` and `headers` Maps (header names lower-cased), `cookies` when a `Cookie` header arrived, `ip`, and `protocol` (`"ws"`/`"wss"`). Use it for room routing, token checks, and logging — before the first message arrives.

## Guarding the door: `verifyClient` and `handleProtocols`

```ts
const wss = new WebSocketServer({
  port: 48520,
  verifyClient: (info) => {
    console.log(info.origin, info.secure);
    return info.origin === "https://good.example";
  },
});
```

- `verifyClient(info)`: `info` is `{ origin, secure, req }` — the `Origin` header value (`""` when absent), whether the upgrade arrived over TLS, and the captured upgrade request. Return `false` (or throw) to refuse: the upgrade is answered **401** and never connects (the client sees error then close 1006).
- `handleProtocols(protocols, req)`: receives the client-offered list and the upgrade request, returns the chosen subprotocol (`""` for none). Overrides the `protocols` allow-list negotiation below.
- **Allow-list negotiation (default):** with `protocols: ["chat", "super"]` and a client offering `["super", "chat"]`, the winner is `"super"` — the first *client-offered* protocol that the server also lists. With no list, the client's first offer wins. With no overlap (or no offer), no subprotocol is negotiated and `ws.protocol` reads `""` on both sides.

## Server handle: lifecycle and broadcast

```ts
wss.on("listening", () => { /* bound (registered handlers fire immediately once) */ });
wss.on("error", (message) => { /* bind failure text */ });
console.log(wss.port());        // bound port (resolves a requested 0)
const everyone = wss.clients(); // live accepted sockets
for (let i = 0; i < everyone.length; i++) {
  everyone[i].send("hello-all");
}
wss.close();                    // stop listening, drop connections
```

Because binding is synchronous in the constructor, a `"listening"` handler registered right after construction fires immediately at registration; a failed bind delivers its message to a later-registered `"error"` handler the same way — and if no `"error"` handler is *ever* registered, the failure instead throws from `wss.port()` / `wss.clients()`. Register `"error"` promptly on servers that must survive port mistakes.

Broadcast pattern: keep no side registry — `wss.clients()` *is* the registry (unless `clientTracking: false`). Iterate and `send` to each live handle; closed sockets retire from the list as their close events fire.

## Accepted sockets are full sockets

Every accepted `ws` carries the complete client surface — `send`/`ping`/`pong`/`close`/`terminate`, `readyState` and constants, `protocol`, `bufferedAmount`, and the `"open"`/`"message"`/`"ping"`/`"pong"`/`"close"`/`"error"` events (no `"unexpected-response"` — that one is client-handshake-only). Ping frames from clients are auto-ponged by the transport before your `"ping"` handler observes them. Full semantics: [messages, frames, and pings](../04-websocket/03-messages-frames-and-pings.md).

One server-specific trap worth memorizing: a `"connection"` handler that throws closes that one socket (abruptly, code 1011 carrying `"handler error"`) without harming the listener or other sockets.

## Per-message deflate in current builds

`perMessageDeflate` options (both sides) map onto the vendored stack's compressor modes: enabling negotiates `permessage-deflate`; the no-context-takeover/concurrency flags select dedicated per-socket streams; `serverMaxWindowBits` (9–15, dedicated mode only) sizes the dedicated compressor window. `level` and `threshold` have no counterpart underneath and are accepted-and-ignored, and client frames are sent uncompressed even when negotiated (allowed by the protocol — a sender may always leave a frame plain). The WebSocket section's frames page tells the whole story; the operator summary is: *negotiation is real, byte savings on the wire are not, in current builds.* Do not budget bandwidth on it.

## Common pitfalls

1. **Waiting for `"listening"` before assuming the port is bound.** Binding is synchronous; handlers fire at registration.
2. **Forgetting `"error"` registration, then being surprised by a throw from `port()`.** Register it, or handle the throw.
3. **Sending before attaching `"message"` in the connection handler.** Attach handlers inside `"connection"`, immediately.
4. **Expecting oversize messages to arrive truncated.** They never arrive; the connection closes (1006).
5. **Building your own client registry alongside `clients()`.** Double bookkeeping drifts. Use `clients()` (with tracking on).
6. **Tuning `backlog`.** Ignored underneath; tune `maxPayload` and `clientTracking` instead.

## Next step

The [WebSocket section](../04-websocket/index.md) — the client, the server, and the wire, in depth.
