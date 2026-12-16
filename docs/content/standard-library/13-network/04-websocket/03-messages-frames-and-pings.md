---
title: "Messages, frames, and pings"
---
## Definition

A WebSocket connection carries data as **frames**: discrete units transmitted within the connection. Most frames carry application data (messages); a small number are control frames. Three frame-level properties account for nearly every observable behavior:

1. **Text frames** carry strings; **binary frames** carry raw bytes. Your handler's parameter shape decides which slot receives which (below).
2. **Ping/pong frames** are the connection's pulse: "are you there?" / "still here." The transport answers pings automatically — your handlers observe, and may also ping manually.
3. **Message boundaries are real here** (unlike raw TCP): one `send` is one message on the far side, reassembled whole. That is the luxury WebSocket buys over transport.

## Text vs binary: the parameter-shape rule

```ts
ws.on("message", (data: string) => { /* text slot */ });
ws.on("message", (data: Buffer) => { /* binary slot */ });
```

- A text frame reaches a `string`-shaped (or untyped) handler parameter **as a string**.
- A binary frame reaches a `Buffer`-shaped parameter **as a Buffer**.
- Both share the single `"message"` slot: there is one handler total; re-registering replaces. The shape of the *latest* registration picks the slot, and cross-kind deliveries convert (bytes ↔ string) rather than vanishing — but code that cares about the distinction declares its parameter deliberately.
- `send(string)` always emits a text frame; `send(Buffer)` always a binary one.

The test suites pin the conversion both ways (hex-rendering binary payloads, string echoes, and mixed handlers). Guidance: pick per-socket discipline — a socket whose protocol is text declares `string` everywhere; a binary protocol declares `Buffer` everywhere. Mixed sockets document the slot choice in a comment at registration.

## Fragmentation and size: `maxPayload` limits

- Senders may fragment a large message across frames; the runtime reassembles before delivery — your handler sees whole messages.
- `maxPayload` (client option; server option) caps **one inbound message**: server default and client cap alike are **16 MiB** unless configured smaller. Over-cap messages are **never delivered** — the connection closes instead (observed as `1006`, because the stack force-closes oversize payloads abruptly rather than completing an orderly `1009` close). Size your caps to your protocol's real maximum message, with headroom, and treat `1006` storms from one peer as a sizing conversation.

## Ping/pong discipline

- `ws.ping(data?)` sends a ping control frame (payload ≤ **123 bytes**, else throw). The peer's transport **auto-pongs** with the same payload immediately.
- `"ping"` events fire on arrival — on the server side *after* the auto-pong is already sent (observe-only by construction); on the client side likewise right before its auto-pong. Registering a `"ping"` handler never duplicates the reply; manual `pong()` exists for when you deliberately want to *also* answer in application code (rare).
- `"pong"` events fire for pongs to *your* pings — the classic liveness pattern: ping on a timer, expect pong, declare dead (terminate) when pongs stop. The test suites pin the full both-directions dance (client pings, server observes + pings back, client observes + answers, server closes from its pong handler).
- Control frames cannot be fragmented and respect the 125-byte control size class (123 payload + 2 header in the classic accounting CP3 enforces on ping/pong sends).

## Closing manners

- `close(code?, reason?)` — orderly close: a close frame is sent, CLOSING now, `"close"` event with (code, reason) when the ending completes. Default `1000`, empty reason. Reserved/invalid codes are the protocol's business; use `1000` normal, `1001` going-away, `1008` policy-violation style codes deliberately.
- `terminate()` — instant drop, no frame: peer sees `1006`. For dead-socket reaping and shutdowns, not for conversation.
- Code `1006` itself is never *sent* — it is the local observation "the line vanished without a close frame." Causes: transport drop, `terminate()` (either side), abort-before-open, refused/upgraded-401 handshakes, `maxPayload` kills.

## Compression behavior in current builds

WebSocket optionally negotiates **permessage-deflate**: whole messages may be transmitted in compressed form (flagged on the frame) when both sides agree. CP3's implementation, precisely:

### What is negotiated (real)

- Client `perMessageDeflate` (boolean or options) adds the extension offer; server `perMessageDeflate` enables acceptance. `ws.extensions` on the client reads back the negotiated value (e.g. `permessage-deflate; client_no_context_takeover; server_no_context_takeover`).
- Server-side mapping: plain enable → shared compressor/decompressor streams; `clientNoContextTakeover` / `serverNoContextTakeover` / `concurrencyLimit > 0` → dedicated per-socket streams; dedicated mode honors `serverMaxWindowBits` 9–15 (3 KiB…256 KiB windows).
- `level` and `threshold` have **no counterparts** underneath and are accepted-and-ignored (offer-side data only, like `concurrencyLimit`'s numeric value).

### What bytes do (the deviation, stated plainly)

- **Client frames are sent uncompressed** even after successful negotiation. This is legal: the protocol allows a sender to leave any frame uncompressed even when the extension is negotiated.
- The vendored server streams in current builds pass bytes through unchanged (the zlib-backed streams are compiled out; mock streams negotiate the extension while moving raw payloads, and compressed-*flagged* frames from a cp3 server reach a cp3 client intact because the client side reads payload bytes without inflating).
- Net effect: **negotiation is real, wire savings are not, today.** A 5,000-character echo with deflate enabled arrives intact and uncompressed-sized. Do not budget bandwidth, and do not promise clients savings, on this extension in current builds. When the backend grows real deflate streams, this page changes — the option spellings above will not.

## `bufferedAmount` as flow signal

`bufferedAmount` counts payload bytes handed to `send`/`ping`/`pong` not yet written out. Writers that must not outrun the connection poll it (or simply rely on the runtime queue — CP3 queues rather than blocking your handler, and handlers must not block the loop regardless). The number is also the honest answer to "did my big send go out yet?" in tests (immediately-after-send reads come back positive for large payloads).

## The two auto-pong orderings

The sides differ in one honest detail. On the **server** (vendored stack), the pong is sent *before* your `"ping"` handler runs — liveness never depends on application scheduling. On the **client** (CP3's own transport), your `"ping"` handler is notified *first*, and the automatic pong goes out immediately after it returns. Both orderings deliver exactly one pong with the ping's payload; neither lets application code veto the reply. Keep ping handlers to pure observation either way.

## Common pitfalls

1. **Assuming chunk-thinking from TCP applies.** WebSocket messages arrive whole; no framing homework.
2. **Ping payload over 123 bytes.** Throws. Control frames are tiny by design.
3. **Replying to pings manually *and* observing auto-pong duplicates.** One automatic pong suffices; manual `pong()` only when deliberately layering.
4. **Reading meaning into `1006`.** It is "no close frame," full stop. Diagnose transport-side.
5. **Budgeting bandwidth on `perMessageDeflate`.** Negotiated, not compressed, today.
6. **Declaring mixed text/binary handlers without noting the slot rule.** Declare the shape deliberately per socket.

## Section recap

Dial with options, speak only when OPEN, one handler per event, text-vs-binary by parameter shape, pings auto-pong, `1006` means vanished, deflate negotiates but does not shrink. That is the WebSocket surface in CP3 — small, honest, and exactly as large as the protocol needs.

## Related chapters

- [Server: WebSockets on the server](../02-server/08-websockets-on-the-server.md) — the listener-shaped summary
- [TLS](../03-transport/03-tls/index.md) — what `wss://` verifies
- [Buffer](/language/17-buffers-and-binary-data/) — `Buffer` payloads and byte rendering
