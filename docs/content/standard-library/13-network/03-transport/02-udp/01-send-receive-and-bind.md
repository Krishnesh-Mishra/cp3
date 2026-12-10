---
title: "Send, receive, and bind"
---
## Definition

A UDP socket has two jobs: **throw** datagrams (`send`) and **catch** datagrams (`"message"` events after `bind`). There is no connect step for the conversation itself — each `send` names its destination from scratch, and replies arrive as new datagrams from whoever sends them. This page walks those jobs plus the address rules that catch people out.

## Creating the socket

```ts
import { createUdpSocket, UdpSocket } from "std/network";

const a = createUdpSocket("udp4");   // IPv4 family
const b = createUdpSocket("udp6");   // IPv6 family
const c = new UdpSocket("udp4");     // class spelling, identical machine
```

- The argument **must** be exactly `"udp4"` or `"udp6"`; anything else throws.
- The socket copies-share one underlying handle (handle semantics like WebSocket): either spelling, same machinery.
- Creating retains the runtime loop: an unclosed socket keeps your program alive — by design, while it might still receive.

## Binding: claiming a door to catch datagrams on

```ts
sock.bind(48244);                          // wildcard of the family (0.0.0.0 / ::)
sock.bind(48244, "127.0.0.1");             // one numeric address only
sock.bind(0, () => { /* bound; address() knows the port now */ });
```

- `bind(port)` listens on the family wildcard (`0.0.0.0` for udp4, `::` for udp6). `bind(port, address)` listens on that **numeric IP literal** — hostnames are rejected (there is no DNS on the UDP path; resolve names yourself first via the [DNS page](../04-dns/index.md)).
- `bind(port, callback)`: the callback runs once bound; the `"listening"` event fires too. Port `0` asks the OS for a free ephemeral port.
- Failures (bad port, address in use, already bound, closed socket) **throw synchronously**.

## Sending: throwing one datagram

```ts
sock.send("ping", 48244, "127.0.0.1");            // string = UTF-8 bytes
sock.send(Buffer.from("bin-1"), 48244, "127.0.0.1"); // raw bytes
```

- `send(data, port, address)`: `data` is a string or a Buffer; `port` a port number; `address` a **numeric literal** of the socket's family (a udp4 socket sending to an IPv6 literal throws; hostnames throw).
- The socket **need not be bound first** — sending from an unbound socket claims an ephemeral source port automatically (libuv behavior).
- **Fire-and-forget:** there is no per-send callback or promise. A *send-time* failure (network unreachable mid-flight) arrives via the `"error"` event. Synchronous misuse — bad port, unparseable address, closed socket — **throws** instead. Know which failures speak which way.

## Receiving: the `"message"` event

```ts
sock.on("message", (msg, from) => {
  // msg: Buffer (owning copy, safe to keep)
  // from: { address: string, port: number, family: "IPv4" | "IPv6" }
});
sock.on("listening", () => {});
sock.on("error", (err) => {});
sock.on("close", () => {});
```

- One handler per event (re-registration replaces), shared by all four events.
- `msg` is an owning `Buffer` copy of exactly the datagram's bytes — it survives the next receive (the runtime recycles one shared 64 KiB read buffer per thread, then copies the delivered datagram exactly once; see the corner box).
- `from.port` is an exact-width port number; `from.family` is `"IPv4"` or `"IPv6"`.
- `"listening"` fires once bind succeeds (the test pattern: `sock.address().port` inside it, then self-send). `address()` returns the bound `{address, port, family}` and **throws when unbound** (no empty-object fallback).
- `bound()` tells you whether bind succeeded and the socket is still open.
- `close()` is idempotent; `"close"` fires once from the libuv close callback.

## The 64 KiB limit and other constraints

- **Truncation:** datagrams larger than the 64 KiB per-thread read buffer are truncated at the buffer boundary. There is no reassembly and no grow-on-demand. (64 KiB is also roughly the largest datagram IPv4 can carry whole, so in practice only pathological senders exceed it — but your receiver will silently clip them.)
- **No multicast/broadcast controls:** no multicast membership, no TTL/loopback setters, no broadcast flags.
- **No dual-stack surprises:** the family is fixed at creation; `bind`/`send` addresses must match it. (`bind("::")` on udp6 follows platform dual-stack defaults; CP3 does not touch the v6-only option.)
- **No `connect()`, no packet-info:** connectionless always; receive flags (truncation notices, etc.) are ignored by the runtime.
- **One loop thread:** all callbacks run on the runtime (libuv) thread that created the socket — never call socket methods from arbitrary OS threads.

## Selecting UDP: protocol design considerations

UDP wins when timeliness beats completeness and your protocol handles loss itself:

- **Discovery/beacons:** "who is there?" pings where a lost packet just retries next round.
- **Live telemetry positions:** the newest value matters; a dropped intermediate is fine.
- **Requests with application-level retry:** route → send → wait-with-timeout → resend (idempotent operations only).

UDP loses when you need "every byte, in order" (that is TCP, previous section) or when you cannot build loss/retry/framing discipline yourself. The trap is choosing UDP for its apparent lack of ceremony and then rediscovering — in production — every reliability feature TCP gives for free. Choose deliberately, per message-shape, not per vibe.

## The shared read buffer

Per thread, the runtime owns one 64 KiB recv buffer and one reused remote-address slot; the libuv alloc callback hands out that same buffer for every receive (zero allocation on the recv path), and the `"message"` delivery makes exactly one owning copy. Sends allocate one request per `send()` (libuv must see the payload until its callback) — per-send, not per-receive. This is why handlers receive a *copy*: the shared buffer is already being overwritten by the next datagram while your handler runs. Concurrency note: because the buffer is per-thread and sockets are loop-bound, two sockets on one loop share the buffer sequentially — never concurrently — which is exactly what makes the design safe.

## Common pitfalls

1. **Hostnames in `bind`/`send` addresses.** Numerals only; resolve via DNS first.
2. **Family mismatches (udp4 → IPv6 literal).** Synchronous throw; match the family.
3. **Expecting delivery guarantees or ordering.** Postcards. Build retry/sequence discipline above UDP when you need it.
4. **Sending more than 64 KiB and expecting whole arrival.** Truncated at the read buffer.
5. **Calling `address()` before bind.** Throws by design; wait for `"listening"` or check `bound()`.
6. **Registering two `"message"` handlers.** Second replaces first.
7. **Forgetting `close()`.** An open socket keeps the program alive (correctly).

## Next step

[TLS](../03-tls/index.md) — putting the lockbox around connections and datagrams alike.
