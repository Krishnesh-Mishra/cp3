---
title: "The server"
---
## Definition

The server end is a listener with a guest book: `new WebSocketServer({...})` binds a door; every accepted call connects via a `"connection"` event carrying a live socket; `wss.clients()` is the guest book you can broadcast to. Everything about the *socket* (states, sends, events) is identical to the client page — this page is only about acceptance: options, the upgrade request, guarding the door, negotiating subprotocols, and lifecycle.

(The five-minute server version lives in the [server section](../02-server/08-websockets-on-the-server.md); this page is the full treatment.)

## Binding the listener

```ts
import { WebSocketServer } from "std/network";

const wss = new WebSocketServer({ port: 48103, protocols: ["chat"] });
wss.on("connection", (ws) => {
  ws.on("message", (message) => { ws.send("echo:" + message); });
});
```

Binding is **synchronous during construction** — by the time the constructor returns, the listener is active (or the bind has failed into the pending-error state below). Options (every key):

| Key | Default | Meaning |
| --- | --- | --- |
| `port` | required | Listening door. `0` = OS-chosen; read back via `wss.port()`. |
| `path` | `"*"` | Upgrade addresses this listener accepts. |
| `host` | all interfaces | Bind address (IP literal or hostname). |
| `tls` | — | TLS options (inline or `tls({...})`; PEM **file** `cert`/`key`). Absent = plain `ws://`. |
| `protocols` | — | Subprotocol allow-list (negotiation below). |
| `maxPayload` | 16 MiB | Largest inbound message; larger ones close the connection undelivered (clients see `1006`). |
| `perMessageDeflate` | disabled | `true` or options object — negotiated; byte behavior per page 3's honesty story. |
| `verifyClient` | accept all | `(info) => bool` gate (below). |
| `handleProtocols` | — | `(protocols, req) => string` picker (below). |
| `backlog` | — | Accepted spelling, **ignored** (no such parameter underneath). |
| `clientTracking` | `true` | `false` ⇒ `clients()` always empty; delivery unaffected. |

## Share a port with HTTP

Use `wss.mountHttp(app)` when HTTP requests and WebSocket upgrades share
one address. Register HTTP routes before mounting. The WebSocket server
owns the listener and takes a snapshot of the HTTP routes.

```ts
import { createServer, WebSocketServer } from "std/network";

const app = createServer();
app.get("/status", (req, res) => { res.text("ready"); });
const wss = new WebSocketServer({ port: 8080, host: "127.0.0.1", path: "/events" });
wss.mountHttp(app);
wss.on("connection", (socket) => { socket.send("connected"); });
```

Configure TLS on the WebSocket server. The HTTP app must be unbound and
have no TLS options of its own. Mount once, leave `app.listen()` out, and
use `wss.close()` to close the shared listener.

## The connection event and the upgrade request

```ts
wss.on("connection", (ws, req) => {
  console.log(req.method);                          // "GET"
  console.log(req.path);                            // path without query
  console.log(req.originalUrl);                     // full address incl. query
  console.log(req.query.get("room"));               // ?room=lobby
  console.log(req.headers.get("sec-websocket-version"));
  console.log(req.cookies.get("sid"));              // when a Cookie header arrived
  console.log(req.ip, req.protocol);                // "ws" or "wss"
});
```

The second argument is populated from the handshake (the test suites pin method/path/query/headers/protocol). Header names are lower-cased in the Map. The accepted socket is already OPEN when this fires — attach its handlers here, immediately.

## Subprotocol negotiation (which language-tag the call uses)

A **subprotocol** is a named dialect both sides agree to speak (`"chat"`, `"super-chat-v2"`, ...). Resolution, in order:

1. If `handleProtocols` is set, its return value wins (`""` = none).
2. Else with a `protocols` allow-list: the **first client-offered** protocol present in the list wins (client order, not server order — offering `["super", "chat"]` to allow-list `["chat", "super"]` negotiates `"super"`).
3. Else (no list): the client's first offer wins.
4. No overlap / no offer: nothing negotiated; `ws.protocol === ""` on both sides.

`handleProtocols(protocols, req)` receives the offered array and the upgrade request; return the chosen name. (Test-suite note: pick by loop index, not fancy expressions — a known compiler quirk with one ternary spelling; loops always work.)

## Guarding the door: `verifyClient`

```ts
const wss = new WebSocketServer({
  port: 48520,
  verifyClient: (info) => info.origin === "https://good.example",
});
```

`info` is `{ origin, secure, req }`: the `Origin` header (`""` when absent), whether the upgrade arrived over TLS, and the captured request. Returning `false` — or throwing — refuses the upgrade with **401** before any socket exists; the dialer sees `"error"` + close `1006` (and `"unexpected-response"` with 401 if it listens for it). This is the server-side gate for origin and token checks; perform header/token validation here or in the connection handler, never after trusting messages.

## Lifecycle and broadcast

- `wss.on("listening", cb)` — fires once bound; registered *after* construction it fires immediately at registration (binding already happened).
- `wss.on("error", (message) => ...)` — bind failure text. A handler registered after a failed bind receives the pending message at registration. With **no** `"error"` handler ever registered, the failure instead **throws from `wss.port()` / `wss.clients()`**.
- `wss.clients()` — live accepted sockets (the handles your connection listeners received). Broadcast by iterating it; closed sockets retire automatically. `clientTracking: false` keeps the list permanently empty (routing unchanged).
- `wss.port()` — bound port (resolves a requested `0`).
- `wss.close()` — stop listening and drop connections. Call it at shutdown; an open listener keeps the program alive (by design).

A `"connection"` handler that throws closes **that socket alone** (abruptly, code `1011`, reason `"handler error"`); the listener and other calls carry on.

## Accepted sockets

Identical surface to the client page — `send`, `ping`, `pong`, `close(code?, reason?)`, `terminate()`, `readyState`/constants, `protocol`, `bufferedAmount`, events `"open"`/`"message"`/`"ping"`/`"pong"`/`"close"`/`"error"`. Differences worth naming:

- `"unexpected-response"` never fires server-side.
- Client pings are **auto-ponged before** your `"ping"` handler runs (your handler observes; the reply is automatic).
- `ws.url` reads `""` (no constructor URL); `ws.extensions` reads `""` (negotiated extensions are a client-side readout).
- `terminate()` on a server socket destroys immediately (peer sees `1006`).

## PerMessageDeflate mapping (server side)

The options map onto the vendored stack's compressor modes: `enabled` (or boolean `true`) negotiates shared-mode compression; any of `clientNoContextTakeover` / `serverNoContextTakeover` / `concurrencyLimit > 0` selects dedicated per-socket streams; in dedicated mode `serverMaxWindowBits` 9–15 picks the compressor window (3 KiB…256 KiB; out-of-range keeps the 256 KiB default). `level`/`threshold` and the numeric value of `concurrencyLimit` have no counterparts and are accepted-and-ignored. Byte-level truth (frames pass through uncompressed in current builds): page 3.

## Common pitfalls

1. **Attaching socket handlers outside `"connection"`.** Attach inside, immediately — early messages are not replayed.
2. **No `"error"` handler, then surprise throws from `port()`.** Register it promptly.
3. **Rolling a parallel client registry.** `clients()` is the registry (tracking on).
4. **Expecting server-order subprotocol wins.** First *client-offered* ∩ allow-list wins.
5. **Trusting `verifyClient` absence as auth.** Default accepts everyone; gate explicitly when it matters.
6. **Tuning `backlog`.** Ignored. Tune `maxPayload`/tracking instead.

## Next step

[Messages, frames, and pings](./03-messages-frames-and-pings.md) — the wire truth.
