---
title: "TCP server"
---
## Definition

A TCP server is a connection-maker: it listens on a door, and every request that connects becomes a fresh `TcpSocket` handed to your `"connection"` handler. From there the conversation is the client's mirror image — chunks in, writes out, half-close manners — except your side never dials.

## Complete server example

```ts
import console from "std/console";
import { createTcpServer, connectTcp } from "std/network";

const server = createTcpServer({ maxConnections: 1000, idleTimeout: 30000 });
server.on("connection", (socket) => {
  socket.on("data", (chunk) => {
    socket.write("echo:" + chunk);
  });
  socket.on("end", () => socket.end());        // peer half-closed: finish politely
  socket.on("error", (err) => console.log(err.message));
});
server.on("error", (err) => console.log(err.message));
server.listen(48241, () => console.log("listening"));

const client = connectTcp("127.0.0.1", 48241);
client.on("connect", () => client.write("ping"));
client.on("data", (chunk) => {
  console.log(chunk);
  client.close();
  server.close();
});
```

Read it as the lifecycle:

1. `createTcpServer(options?)` builds the listener (options: next page).
2. `"connection"` fires per accepted socket, already connected (no `"connect"` replay on server sockets).
3. Chunks echo back; peer EOF (`"end"`, their FIN) is answered with your own `end()` — both halves closed, then `"close"` on both sides.
4. `listen(port, callback?)` binds and calls back once bound. Bind failures (port in use, bad host) **throw synchronously** — construction-of-the-door errors are startup errors, catch them in startup code.
5. `server.close()` stops listening **and closes every live connection immediately** — queued unflushed bytes are discarded; there is no graceful drain. Shutdowns must account for in-flight conversations themselves.

## Server handle surface

| Member | Meaning |
| --- | --- |
| `on("connection", cb)` | New accepted `TcpSocket`. |
| `on("listening", cb)` | Bound (also fires the listen callback). |
| `on("close", cb)` | Listener closed. |
| `on("error", cb)` | `err` is a CP3 `Error` (message-prefix codes, as on sockets). |
| `listen(port, callback?)` | Bind `0.0.0.0` (all IPv4 interfaces). |
| `listen(port, host, callback?)` | Bind the given IPv4/IPv6 **literal** (no hostnames on listen; `"::"` is dual-stack where the platform allows). |
| `close()` | Stop listening; destroy all live connections now. |
| `listening()` | Is the door open? |
| `addressPort()` | Bound port (resolves `listen(0)`); `0` when not listening. |
| `connectionCount()` | Live accepted sockets right now. |

One handler per server event (replacement rule, as everywhere in transport).

## Echo done right vs echo done naively

The loop above is the *shape* to copy, with one honest upgrade for real protocols: the naive echo treats each chunk as a message. For byte-stream echo that is fine (bytes out = bytes in); the moment your protocol has *messages*, the framing accumulator from the client page belongs here too — read chunks into a buffer, dispatch complete messages, write framed replies.

## Connection lifecycle states

Per accepted socket, the honest state story:

1. `"connection"` (connected, readable/writable).
2. Optional `pause()` → `"data"` stops (bytes wait in kernel) → `resume()`.
3. Peer FIN → `"end"` (you may still write; their side is done sending).
4. Your `end()` → FIN back; when both FINs exchanged and buffers drain → `"close"`.
5. At any point: `"error"` (refused/reset/timeout/EPIPE) then `"close"`; or your `close()` → `"close"` with queued bytes discarded.

`connectionCount()` tracks live sockets across all of it. `close()` on the server jumps every socket straight to step 5's destroy.

## Accepts beyond the cap vanish silently

With `maxConnections` set (next page), over-cap accepts are closed immediately: no `"connection"` event, no error event — the peer simply sees a close/reset. That silence is deliberate (a melting server should shed load, not log it per request), but it means capacity-shedding is invisible in your handlers. If you need visibility, count via `connectionCount()` sampling or enforce caps in your own accept logic before the option does it for you.

## Common pitfalls

1. **Expecting `server.close()` to drain gracefully.** It destroys. Finish conversations first.
2. **Hostnames on `listen`.** Literals only (v4/v6); resolve names yourself beforehand if needed.
3. **Treating bind failure as an event.** It throws synchronously (bad port, in use, bad host).
4. **Assuming accepted sockets fire `"connect"`.** They are already connected at `"connection"`.
5. **Forgetting peer-EOF handling.** Answer `"end"` with `end()` or the socket lingers half-open.
6. **No `"error"` handler on server or sockets.** TCP failures are routine weather; unhandled, they surface as process trouble. Attach handlers in the connection callback immediately.

## Next step

[Socket options and back-pressure](./03-socket-options.md) — `threads` demystified, caps, idle timeouts, and the `write()` boolean.
