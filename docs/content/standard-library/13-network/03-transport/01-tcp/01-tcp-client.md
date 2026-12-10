---
title: "TCP client"
---
## Definition

Dialing a TCP connection is like picking up a connection to another program: you name the machine and door (host + port), the connection is built asynchronously, and then bytes flow both ways. CP3's client is deliberately **not a promise**: `connectTcp` hands you the socket immediately, and outcomes arrive as events (`"connect"`, `"data"`, `"error"`, `"close"`), exactly like Node's `net` sockets that this surface mirrors.

## Dialing: the three spellings

```ts
import { connectTcp, TcpSocket } from "std/network";

const a = connectTcp({ host: "127.0.0.1", port: 8080, timeout: 5000 });
const b = connectTcp("127.0.0.1", 8080);                  // host/port/timeout convenience
const c = new TcpSocket("127.0.0.1", 8080, 5000);          // class spelling, same machine
```

- **Object form:** `{ host, port, timeout?, idleTimeout?, maxWriteBuffer? }` — every client option (page 3 explains each). `host` defaults to `127.0.0.1` in the options struct; `port` is required in practice (0 is rejected).
- **Convenience form:** `connectTcp(host, port, timeout?)`.
- **Host values:** IPv4/IPv6 literals fast-path; hostnames resolve through DNS (libuv, first result wins). Invalid host/port values throw synchronously (a catchable Error).
- **`timeout`** is the *connect* deadline in milliseconds (default **10000**). Expiry emits `"error"` (`ETIMEDOUT: connect timeout after N ms`) then `"close"`. `timeout: 0` disables the connect timer — the operating system's own (long) TCP timeout then governs.

## Using the connection: events and writes

```ts
const client = connectTcp("127.0.0.1", 48241);
client.on("connect", () => { client.write("ping"); });
client.on("data", (chunk) => {
  console.log(chunk);      // string or Buffer, by handler parameter shape
  client.close();
});
client.on("error", (err) => { console.log(err.message); });
client.on("close", () => {});
```

The socket surface (identical on client and accepted sides):

| Member | Meaning |
| --- | --- |
| `on("data", cb)` | A chunk arrived: raw connection bytes, no framing. String-shaped parameter → string chunk; Buffer-shaped → Buffer chunk. |
| `on("connect", cb)` | Client side only: the dial completed (server-side sockets are already connected when `"connection"` fires; no replay). |
| `on("end", cb)` | The peer half-closed (sent FIN): no more data from them; you may still write. |
| `on("close", cb)` | The socket is fully closed (after end/error/close()/destroy). |
| `on("error", cb)` | `err` is a real CP3 `Error` (`err.message`/`err.name`/`err.stack`). The Node-style code is a **message prefix**, not a property: `"ECONNREFUSED: ..."`, `"ETIMEDOUT: ..."`, `"EPIPE: ..."`. CP3 `Error` has no `.code` — read the prefix. |
| `on("drain", cb)` | The write queue fell back below the high-water mark after reaching it (page 3). |
| `write(string \| Buffer)` | Queue bytes; returns `false` when the queue is full (wait for `"drain"`; bytes are still queued). Safe before `"connect"`: flushed on connect. |
| `end(data?)` | Queue `data` if given, flush, then half-close (FIN): still readable until the peer's EOF. Writes after `end()` return `false` without queueing (plus an error event). |
| `close()` | Destroy immediately; queued-but-unsent bytes are discarded. |
| `pause()` / `resume()` / `isPaused()` | Stop / restart `"data"` delivery (kernel bytes wait, never lost). |
| `isClosed()` / `isConnected()` | State reads. |
| `bufferedBytes()` | Queued-but-not-yet-written byte count (the back-pressure meter). |
| `remoteAddress()` / `localAddress()` | `"ip:port"` text (IPv6 bracketed: `"[::1]:8080"`); `""` when not connected. |
| `remotePort()` / `localPort()` | Door numbers (exact-width integers). |

One handler per event: registering a second handler for the same event **replaces** the first. Plan handler registration accordingly (the replace-not-append rule is shared with WebSocket and UDP sockets).

## Framing: the homework TCP assigns you

Since chunks arrive in arbitrary splits, any real protocol needs boundaries. The two standard mechanisms:

1. **Delimiter framing** (text protocols): accumulate into a string buffer; split on your delimiter (`"\n"` for line protocols); keep the remainder for the next chunk.
2. **Length-prefix framing** (binary protocols): read a fixed-size header saying "the next N bytes are one message"; accumulate until N bytes are present; dispatch; repeat.

```ts
let pending = "";
socket.on("data", (chunk: string) => {
  pending = pending + chunk;
  let cut = pending.indexOf("\n");
  while (cut >= 0) {
    const line = pending.slice(0, cut);
    pending = pending.slice(cut + 1);
    handleLine(line);
    cut = pending.indexOf("\n");
  }
});
```

(That accumulator pattern — never assume one chunk equals one message — is the single most important TCP habit. Line-splitting, `indexOf`, and `slice` are the text-chapter tools doing the work.)

## Shutdown manners

- **`end()` is a half-close:** you promise no more writes (FIN) but keep reading until the peer's EOF. The standard client sequence: `end()` after your last write, act on `"end"` when the reply stream finishes, then the socket closes itself. respond-to-EOF with your own `end()` is the classic echo-server shape (next page).
- **`close()` is a destroy:** queued bytes vanish. Use it for exits and errors, not for orderly shutdowns.
- **Early writes are queued, not lost:** writing before `"connect"` is legal and flushes on connect (Node-style). Writing on a closed/ended socket returns `false` and emits an error without queueing.

## Where chunk sizes come from

`"data"` chunks are libuv read sizes (up to 64 KiB buffers), coalesced/split by the kernel and the peer's write pattern. Nothing in your code controls the split points — which is precisely why framing logic must tolerate every split, including a delimiter straddling two chunks and a header arriving one byte at a time under load. (Under memory pressure CP3 handlers always run on the one runtime loop thread; a handler that blocks the loop stalls every socket on it — keep handlers small and queue big work.)

## Common pitfalls

1. **Assuming one `write` = one `"data"` event on the far side.** Chunking is arbitrary. Frame your messages.
2. **Awaiting `connectTcp` like a promise.** It returns the socket immediately; outcomes are events.
3. **Hunting for `err.code`.** The code is the message prefix (`err.message` starts `ECONNREFUSED:` etc.).
4. **Writing after `end()` and expecting delivery.** Returns `false`, queues nothing, errors.
5. **Registering two `"data"` handlers expecting both to fire.** Second replaces first.
6. **No connect timeout on a dial that must finish.** Default 10 s; `0` means the OS default can be minutes.

## Next step

[TCP server](./02-tcp-server.md) — the other end of the connection.
