---
title: "The client"
---
## Definition

The client end of a WebSocket call works like dialing a phone:

1. You construct `new WebSocket(url)` — the call starts ringing (**CONNECTING**).
2. The handshake completes — you may now speak (**OPEN**, the `"open"` event).
3. Either side hangs up (**CLOSING** the instant `close()` is called, then **CLOSED** with a code explaining the ending).

This page teaches dialing, the state machine, the options object, and every client event. The server end is next page; wire-level truth (frames, pings, compression) is page 3.

## Dialing: constructor spellings

```ts
import { WebSocket } from "std/network";

const a = new WebSocket("ws://127.0.0.1:9000/");
const b = new WebSocket("ws://127.0.0.1:9000/", ["chat", "super"]);  // offered subprotocols
const c = new WebSocket("wss://example.com/events", "chat", { origin: "https://app.example.com" });
```

- **URL:** `ws://` (plain) or `wss://` (TLS — verified exactly like `https://`: embedded Mozilla bundle, hostname check, TLS 1.2 floor; `SSL_CERT_FILE` override applies).
- **Protocols (optional 2nd arg):** one name (`"chat"`) or a list (`["chat", "super"]`) offered in the handshake (`Sec-WebSocket-Protocol`). The server picks one (server page); the negotiated value reads back as `ws.protocol` (`""` when none agreed).
- **Options (optional 3rd arg):** the Node-`ws`-style object below.

### Client options, field by field

| Option | Default | Meaning |
| --- | --- | --- |
| `headers` | — | Extra handshake headers: a `Map<string, string>` or a `Headers` object. Framing-owned names are skipped (`Host`, `Connection`, `Upgrade`, any `Sec-WebSocket-*`); lines containing CR/LF are dropped. |
| `origin` | — | Sends one `Origin: <value>` handshake header (what browser pages send automatically; set it when a server's `verifyClient` checks it). |
| `maxPayload` | `0` = 16 MiB cap | Largest inbound frame accepted. A larger frame fails the connection (error, then close `1006`) and is never delivered. |
| `handshakeTimeout` | `0` (none) | Milliseconds to complete the handshake. Expiry fails the client with `std/network: WebSocket handshake timed out` (error, then close `1006`); it never opens. |
| `perMessageDeflate` | — | `permessage-deflate` offer: `true`, or `{ enabled?, level?, threshold?, clientNoContextTakeover?, serverNoContextTakeover?, serverMaxWindowBits?, concurrencyLimit? }`. Offer-side only in current builds — see page 3's honesty story before budgeting bandwidth on it. |
| `skipUTF8Validation` | `false` | Accepted for spelling compatibility; a **no-op** (the client does not validate UTF-8; servers always validate text frames). |

## The ready-state machine

`ws.readyState` reads a number at all times; constants exist as both instance and static spellings (`ws.OPEN`, `WebSocket.OPEN`):

| Value | Name | When |
| --- | --- | --- |
| `0` | `CONNECTING` | Right after construction, before `"open"`. |
| `1` | `OPEN` | Handshake complete; `send`/`ping`/`pong` legal. |
| `2` | `CLOSING` | Synchronously after `close()` is called. |
| `3` | `CLOSED` | The `"close"` event has fired. |

The test-pinned lifecycle: `0` at construction → `1` inside `"open"` → `close()` makes it `2` in the same tick → `3` inside `"close"` with the final code.

## Properties

- `ws.url` — the constructor URL (client side; `""` on server-accepted sockets).
- `ws.protocol` — negotiated subprotocol, `""` when none.
- `ws.extensions` — negotiated `Sec-WebSocket-Extensions` value (e.g. `"permessage-deflate; client_no_context_takeover"`), `""` when none. Client-readable; accepted server sockets report `""`.
- `ws.bufferedAmount` — payload bytes handed to `send`/`ping`/`pong` not yet written out. Right after queueing a large send it reads positive (the test pins `> 0` in the same tick): your "is the connection backed up?" meter.

## Methods

| Method | Meaning |
| --- | --- |
| `send(data)` | Text frame for a string; binary frame for a Buffer. **Throws unless OPEN.** |
| `ping(data?)` | Ping control frame; the peer auto-pongs. Payload over 123 bytes throws. Throws unless OPEN. |
| `pong(data?)` | Manual pong control frame. Same 123-byte cap and OPEN rule. |
| `close(code?, reason?)` | Orderly close: starts the closing handshake (defaults: `1000`, empty reason), `readyState` → CLOSING immediately. On a still-CONNECTING socket it aborts the attempt (close reports `1006`). |
| `terminate()` | Drop the transport now, no close frame; the peer sees abnormal closure `1006`. |

Send callbacks and per-send compression hints (Node-`ws` spellings) are **not** offered — plain `send(data)` is the whole verb.

## Events (`ws.on(event, handler)`; one handler per event — later registration replaces)

- **`"open"`** `()` — handshake done; speak now.
- **`"message"`** `(data)` — a data frame arrived. Text frames reach a string-shaped parameter; binary frames a Buffer-shaped one (the handler's parameter shape picks the slot; page 3 explains the conversion rule). Both share the one `"message"` slot.
- **`"ping"` / `"pong"`** `(data)` — control frames, payload delivered like message data. Ping frames are **auto-ponged by the transport** (the pong goes out right after your handler runs), so a `"ping"` handler *observes*; it never needs to reply and never duplicates the reply.
- **`"close"`** `(code, reason)` — the call ended. `1006` = no close frame accompanied it (transport drop, `terminate()`, abort-before-open, refused handshake).
- **`"error"`** `(err)` — transport/handshake failure. An error is followed by `"close"` with `1006`.
- **`"unexpected-response"`** `(statusCode, statusText)` — the handshake was answered with a non-101 status (a plain HTTP server, a `verifyClient` refusal at 401, ...). Fires **before** `"error"`/`"close"`, and the socket never opens. Client-only event.

An open socket keeps your program alive (pending work). Close it when the exchange finishes — the test suites all end with `ws.close()` inside their `"message"` handlers for exactly this reason.

## The refused handshake, walked through

Dial a WebSocket URL at a plain HTTP server that answers 401:

1. `"unexpected-response"` fires with `(401, <reason text>)`.
2. `"error"` fires.
3. `"close"` fires with `1006`.
4. `"open"` never fires.

The distinction that matters: `"unexpected-response"` is not an alternative failure — it is the *courtesy detail* before the standard error/close pair. Always handle `"error"`+`"close"` as the ground truth; use `"unexpected-response"` only to nice-log the status.

## The binary-slice conversion rule

Text vs binary delivery is chosen by the handler's declared parameter shape: an untyped/`string` parameter subscribes to the *text slot*; a `Buffer` parameter to the *binary slot*; both share the `"message"` event name (one handler total — registering replaces, and the shape of the *latest* registration decides the slot). A text frame arriving at a Buffer-shaped handler (and vice versa) still converts (bytes ↔ string) per the shared conversion rule rather than vanishing — but code that *cares* about the text/binary distinction should declare its parameter shape deliberately. Page 3 walks the frame level.

## Common pitfalls

1. **Sending before `"open"`.** Throws. Subscribe first, send inside `"open"`.
2. **Expecting a second handler registration to add.** It replaces. One handler per event.
3. **Ignoring `"error"` because `"close"` also fires.** Handle error for diagnosis; close for lifecycle. Both come.
4. **Treating `1006` as a clean hangup.** It means *no close frame*: drop, terminate, abort, or refusal.
5. **Forgetting to close.** Open sockets keep programs alive — by design.
6. **Ping payloads over 123 bytes.** Control-frame cap; throws.
7. **Assuming `perMessageDeflate` shrinks your client frames.** Offer-side only today (page 3).

## Next step

[The server](./02-the-server.md) — accepting calls and ringing the other side.
