---
title: "A custom TCP protocol client, shared"
---
## Definition

This page builds a tiny request/response protocol over raw TCP and exposes it the way a real package would: one shared pool behind every loop, per-caller handles, and `close`/`quit` verbs the application actually wants. The wire protocol is deliberately minimal — a 4-byte big-endian length prefix followed by the payload bytes, one reply per request, replies in request order per connection, no server-initiated messages — because the point is not the protocol. The point is the machinery every protocol needs once twenty loops share it: framing, response matching, write safety, and lifecycle.

The socket primitives are the ones from [TCP client](../../13-network/03-transport/01-tcp/01-tcp-client.md): `connectTcp(host, port, timeout?)` returns the socket **immediately** (it is not a promise), outcomes arrive as `"connect"` / `"data"` / `"error"` / `"close"` events, `write(string | Buffer)` queues bytes and answers whether the queue is full, and writing before `"connect"` is legal — bytes flush on connect. One handler per event: a second registration **replaces** the first.

## The cautionary core: never write to a socket from a foreign loop

Start with the failure this whole design exists to prevent, because it is the reason `SharedResource` has an owner thread at all.

A socket is not a thread-safe byte sink. Underneath, the runtime drives it with libuv on **one** specific event loop: reads are posted to that loop, writes are queued onto that loop's io machinery, and the handle's callbacks assume they are touched from that thread. The historical lesson — learned the hard way with a Redis-style client before `SharedResource` existed — is what happens when a socket created on loop A is written to from loop B: the foreign `uv_write` wedges the client (and in the worst form, crashes the process). Nothing about the application code looked wrong; the same client worked flawlessly from a single loop. The bug was purely *where the write was issued from*, and no amount of care, locking discipline in application code, or "only one loop writes at a time" promises fixes it, because the hazard is the loop-affinity of the underlying handle, not contention between callers.

Read that lesson as a design law for everything below:

> **A protocol object must be born on one loop, and every operation on it — above all every socket write — must be issued from that loop's thread.**

`SharedResource` enforces the first half for you: the factory runs on the owner thread, so a socket opened inside the factory is born on the owner loop. The second half is yours: all socket work must live inside methods of the shared object `T`, which the runtime forwards to the owner thread. Application code never sees the socket. That is also why a bare `TcpSocket` cannot be the shared object `T` in v1 — std nominal transport methods do not forward; you wrap the socket in your own user class and forward the wrapper's methods instead. This page is exactly that wrapper, grown up into a pool.

## Architecture: pool head vs per-connection state

Two classes, two jobs, and the split is the design:

| Piece | Job | Lives where |
| --- | --- | --- |
| `LineConnection` (internal) | Owns **one** socket: its byte accumulator, its pending-request queue, its dead/alive state. Frames outbound payloads, reassembles inbound frames, matches replies FIFO. | Created inside the factory (or by the pool head) on the owner thread; touched only there |
| `EchoPool` (the shared `T`) | Owns the connections. Picks one per request (round-robin), delegates, replaces dead ones, shuts everything down on `disconnect()`. | The `SharedResource<T>` underlying object, on the owner thread for its whole life |
| Handle adapters (`close`, `quit`) | Worker-local verbs: `close` releases this handle; `quit` forwards the pool-wide goodbye. | Each caller's loop |
| `createClient(host, port, options)` | The package door: builds the canonical key, picks `getOrCreate` vs `create` by `shared`, hands back the handle promise. | Each caller's loop |

Application code touches only handles. `await client.request("hello")` is a forwarded `EchoPool.request` call: it runs on the owner thread, and its promise settles on the caller's loop.

### The wire format

```
request:  [length u32 BE][payload bytes]        length = payload byte count, header excluded
reply:    [length u32 BE][payload bytes]        same framing, in request order, per connection
```

Two protocol contracts follow from having **no request id** in the frame, and the whole matching design depends on them:

1. The server sends **exactly one reply per request**, in the order requests arrived **on that connection**.
2. The server sends **no unsolicited messages** on a request connection.

If your real protocol violates either — out-of-order replies, server pushes, broadcast fan-out — it needs ids or message types in the frame (the token-Map variant below shows where they slot in), or a connection per logical channel. FIFO-by-position is a protocol property you purchase, not a default you inherit.

### The canonical key

```ts
export function createClient(host: string, port: f64, options: { poolSize: f64; shared: bool }) {
  const key = "tcp://" + host.toLowerCase() + ":" + `${port}`;
  // ...
}
```

Address in, tuning out — the standing rule. Host and port decide identity; `poolSize` and any timeouts are tuning and stay out of the key (the first-created pool is the shared one; a second caller's different `poolSize` does not fork it). Canonicalise what the runtime cannot: host case is normalised here because the runtime compares key bytes exactly after hashing. If your deployment has a default port, normalise "omitted" and "explicit default" to one spelling here too.

## Framing: BE32 reassembly (split and coalesced)

TCP gives you chunks, not messages: a reply may arrive one byte at a time, split mid-header, or three replies coalesced into a single `"data"` event. The accumulator pattern handles all three with one loop: append the chunk to a `Buffer`, then while a complete frame is present, cut it off the front and dispatch; whatever remains (a partial header or partial payload) waits for the next chunk.

```ts
function frameMessage(payload: string): Buffer {
  const body = Buffer.from(payload);
  const header = Buffer.alloc(4);
  header.writeUInt32BE(parseTo<f64>(body.length), 0);
  return Buffer.concat([header, body]);
}
```

Buffer lengths are `usize` and indexes are `isize` while the numeric writers/readers speak `f64`, so the conversions `parseTo<f64>(...)` / `parseTo<isize>(...)` are explicit in CP3 — noise, but honest noise, paid once inside the framing helpers so no other code sees it.

Inside the connection, the same helper pair drives reassembly:

```ts
// class LineConnection — owner-thread only
pendingBytes: Buffer = Buffer.alloc(0);

drainFrames(): string[] {
  const complete: string[] = [];
  while (parseTo<f64>(this.pendingBytes.length) >= 4) {
    const size = this.pendingBytes.readUInt32BE(0);
    if (size > MAX_PAYLOAD) {
      this.failConnection("frame too large");   // desync guard, below
      return complete;
    }
    if (parseTo<f64>(this.pendingBytes.length) < 4 + size) {
      break;                                     // partial frame: wait for more bytes
    }
    const end = 4 + size;
    const body = this.pendingBytes.subarray(4, parseTo<isize>(end)).toString();
    complete.push(body);
    const restStart = parseTo<isize>(end);
    const restEnd = parseTo<isize>(parseTo<f64>(this.pendingBytes.length));
    // Copy the remainder out: subarray is a shared window, and the
    // accumulator must never alias bytes a caller still holds.
    this.pendingBytes = Buffer.from(this.pendingBytes.subarray(restStart, restEnd));
  }
  return complete;
}
```

Three rules are doing the work:

- **Never assume one chunk = one message.** The `while` loop, not an `if`, is what makes coalesced replies correct; the early `break` is what makes split replies correct.
- **Bound the frame.** A length prefix above your protocol's `MAX_PAYLOAD` is not a big message, it is desynchronisation (or a hostile/broken peer). Fail the connection loudly rather than buffering unboundedly waiting for bytes that will corrupt every following match.
- **Copy the remainder.** `subarray` aliases the same storage; retaining a window retains the whole accumulated buffer. `Buffer.from(...)` on the remainder keeps the accumulator's storage proportional to unframed bytes only.

## Per-connection FIFO matching

Each connection owns a queue of pending requests, in write order. Each entry is a resolver pair — `Promise.withResolvers<T>()` is the documented bridge from callback/event style to promise style — so the data handler can settle exactly the request at the head of the queue when a complete reply frame arrives.

```ts
class PendingReply {
  promise: Promise<string>;
  resolveReply: (value: string) => undefined;
  rejectReply: (reason: string) => undefined;
  constructor() {
    const r = Promise.withResolvers<string>();
    this.promise = r.promise;
    this.resolveReply = r.resolve;
    this.rejectReply = r.reject;
  }
}
```

The connection's entry points are then small and synchronous:

```ts
// class LineConnection — owner-thread only
queueHead: f64 = 0;
queue: PendingReply[] = [];
dead: bool = false;

enqueue(entry: PendingReply): undefined {
  this.queue.push(entry);
  return undefined;
}

onReplyFrame(payload: string): undefined {
  const entry = this.queue[this.queueHead];
  if (entry === undefined) {
    // A reply with nobody waiting: the peer violated one-reply-per-request,
    // or a timed-out request already consumed its slot (see timeouts).
    // Either way the FIFO can no longer be trusted.
    this.failConnection("unsolicited reply");
    return undefined;
  }
  this.queueHead = this.queueHead + 1;
  entry.resolveReply(payload);
  return undefined;
}
```

(`queueHead` as an index instead of repeated front-removal keeps the hot path allocation-free; compact the array when the head passes a threshold, e.g. slice the live tail back in `onReplyFrame`.)

The socket wiring is registered once, at connection birth, on the owner loop:

```ts
socket.on("data", (chunk: Buffer): undefined => {
  this.pendingBytes = Buffer.concat([this.pendingBytes, chunk]);
  const frames = this.drainFrames();
  for (let i: f64 = 0; i < parseTo<f64>(frames.length); i++) {
    this.onReplyFrame(frames[i]);
  }
  return undefined;
});
socket.on("error", (err) => { this.failConnection(err.message); });
socket.on("close", () => { this.failConnection("connection closed"); });
```

Notes that matter:

- **One handler per event, registered once.** Registering a second `"data"` handler replaces the first — there is no append. All protocol state is therefore funnelled through the single handler above, never through per-request listeners.
- **Handler shape picks the chunk type.** A `Buffer`-shaped parameter delivers raw bytes; a `string`-shaped one delivers decoded text. Framing wants bytes.
- **`"error"` then `"close"` both fire** on failure paths. `failConnection` must be idempotent: the first call drains and rejects the queue, marks the connection dead, and the second is a no-op. The error message prefix (`ECONNREFUSED:`, `ETIMEDOUT:`, `EPIPE:`) is worth preserving into the rejection reason — it is diagnostics you will want at 3 a.m.

`failConnection(reason)` is the connection's single failure door:

```ts
failConnection(reason: string): undefined {
  if (this.dead) { return undefined; }
  this.dead = true;
  while (this.queueHead < parseTo<f64>(this.queue.length)) {
    this.queue[this.queueHead].rejectReply(new Error(reason));
    this.queueHead = this.queueHead + 1;
  }
  this.queue = [];
  this.queueHead = 0;
  this.socket.close();
  return undefined;
}
```

Rejecting with a real `Error` keeps the failure legible on every caller's loop: the runtime routes the forwarded call's rejection home, and the package's reason text arrives intact.

## The request path: enqueue + write, atomically

Here is the invariant the foreign-loop lesson buys you, stated as a rule for the owner thread:

> **Picking the connection, enqueueing the pending entry, and writing the frame must happen in one synchronous stretch — no `await` in between.**

The owner loop runs one task at a time, but an `await` in the middle of your method lets the next forwarded call start (and write its bytes) before your write lands. The FIFO would then match replies to the wrong requests: bytes and queue would disagree about order, permanently, for that connection. Keeping the three steps synchronous makes the pairing atomic with respect to every other caller, because no other owner-thread code can run in between.

```ts
// class EchoPool — the shared T, owner-thread only
connections: LineConnection[] = [];
nextConnection: f64 = 0;

async request(payload: string): Promise<string> {
  const conn = this.pickConnection();
  const entry = new PendingReply();
  conn.enqueue(entry);                       // 1. queue first...
  conn.socket.write(frameMessage(payload));  // 2. ...then write, same stretch
  return await entry.promise;
}

pickConnection(): LineConnection {
  const count = parseTo<f64>(this.connections.length);
  const conn = this.connections[this.nextConnection];
  this.nextConnection = this.nextConnection + 1;
  if (this.nextConnection >= count) { this.nextConnection = 0; }
  return conn;
}
```

Enqueue **before** write, not after: if the reply could somehow be processed before the write call returned (it cannot on a single loop — the reply arrives as a later task — but ordering the code this way costs nothing and makes the invariant visible), the entry is already in place.

Round-robin connection choice is the simplest scheduling that spreads load; it is also a deliberate choice, not a default to sleepwalk into. Alternatives worth naming: least-pending (pick the connection with the shortest queue), sticky-per-key (route by a payload key so related requests share a connection), or one connection total (`poolSize: 1`, FIFO-serialised — correct and often plenty, since the loop interleaves other work while one reply is in flight). Whatever you choose, choose it in the pool head: scheduling is package-owned, and it must be *somewhere* explicit.

**Backpressure is a design decision, so make it one.** Both ends can fill:

- `socket.write` returning `false` means the socket's write queue is at its high-water mark — the bytes are still queued, delivery is not lost; `false` is a flow signal ("slow down"), not a failure. On a shared pool, the pressure valve is the pending queue, not the socket: bound in-flight requests per connection (a constant like `MAX_IN_FLIGHT = 64`) and reject new arrivals immediately with a legible error (`"pool busy"`) instead of queueing unboundedly behind a slow peer. An unbounded queue converts a slow server into unbounded memory in your process.
- The peer side is symmetric: a server that never reads will eventually fill kernel buffers, and your writes keep queueing in-process. The in-flight bound is what turns that into a fast, attributable rejection.

## The pool head and the package door

```ts
import { SharedResource } from "std/concurrency";

interface ClientOptions { poolSize: f64; shared: bool; }

class EchoPool {
  connections: LineConnection[] = [];
  nextConnection: f64 = 0;

  constructor(connections: LineConnection[]) {
    this.connections = connections;
  }

  async request(payload: string): Promise<string> {
    // pick + enqueue + write, synchronously, on one connection (above)
    // ...
  }

  async disconnect(): Promise<undefined> {
    for (let i: f64 = 0; i < parseTo<f64>(this.connections.length); i++) {
      this.connections[i].shutdown();
    }
    this.connections = [];
    return undefined;
  }
}

export function createClient(host: string, port: f64, options: ClientOptions) {
  const key = "tcp://" + host.toLowerCase() + ":" + `${port}`;
  const factory = () => new EchoPool(makeConnections(host, port, options.poolSize));
  const adapters = {
    close: (resource) => resource.release(),
    quit: (resource) => resource.disconnect(),
  };
  if (options.shared) {
    return SharedResource.getOrCreate(key, factory, adapters,
      async (resource: EchoPool): Promise<undefined> => {
        await resource.disconnect();
        return undefined;
      });
  }
  return SharedResource.create(factory, adapters,
    async (resource: EchoPool): Promise<undefined> => {
      await resource.disconnect();
      return undefined;
    });
}
```

(Two honest simplifications in that sketch, both unpacked below: `makeConnections` must decide what to do about connect completion, and on a `shared: true` handle the `quit` adapter is pool-wide — it disconnects the pool for *every* holder, which is why the next section's guidance is "offer `quit` only when the goodbye is safe for everyone" and otherwise expose `close` alone.)

Application code then reads exactly like the Redis/PostgreSQL shape:

```ts
const client = await createClient("10.0.0.5", 9111, { poolSize: 4, shared: true });
const reply = await client.request("hello");
client.close();   // this handle's release; other loops unaffected
```

### Factory: synchronous birth vs async connect handshake

`connectTcp` returns the socket at once; the connection completes (or fails) later, as events. That forces the factory fork:

| Factory | Shape | Consequence |
| --- | --- | --- |
| **Sync** `() => new EchoPool([...])` | Sockets created, handlers registered, pool handed out immediately. Writes before `"connect"` queue in the socket and flush on connect. | A refused/timed-out connect does **not** fail creation — `getOrCreate` succeeds, handles are delivered, and the failure surfaces later as requests rejecting via the connection's `"error"`/`"close"` path. Acceptable only because that path exists (fail-all-pending, mark dead, replace). |
| **Async** `async () => { ... await ready ... }` | The factory awaits each socket's `"connect"` (racing `"error"`/`"close"`) on the owner loop before returning the pool. | Handles are handed out only against proven-live connections. Failure rejects **every** waiter, evicts the entry, and the next `createClient` retries cleanly. This is the right shape when "client created" must mean "server reachable". |

The async handshake is a `Promise.withResolvers` registered against the socket's events inside the connection constructor:

```ts
// inside LineConnection's constructor (owner thread)
const ready = Promise.withResolvers<undefined>();
socket.on("connect", () => ready.resolve(undefined));
socket.on("error", (err) => ready.reject(err));
this.readyPromise = ready.promise;
```

and the factory awaits `readyPromise` for every pooled connection before constructing the pool. Two caveats the builder owns:

- **One handler per event cuts both ways.** The ready-race and the protocol's error handling both want `"error"`. Register one handler that does both jobs (settle ready-reject *and* fail pending), or chain states inside the class (`connecting → open → dead`) settled by the single handler. Never register a second `"error"` handler expecting both to fire.
- **The connect timeout is yours to bound.** `connectTcp`'s `timeout` option defaults to 10000 ms; `timeout: 0` disables it and lets the OS govern (minutes). For an async factory, pass an explicit deadline — an unbounded handshake holds every concurrent waiter hostage to the OS retransmit timer.

For a **pool**, await readiness for all connections (concurrently, `Promise.all` over the ready promises), but decide the partial-failure policy explicitly: all-or-nothing (any failure fails the factory; retry builds all fresh) is simpler and usually right for a `shared: true` pool — a half-pool silently serving at half capacity is an operational riddle. Log the chosen policy in the package docs; applications will ask.

### If your protocol has request ids or pushes

The FIFO design above is the smallest correct thing for an in-order, one-reply, no-push protocol. Two upgrades slot into the same skeleton without changing ownership:

- **Request ids:** put a token in the frame (your protocol's business), keep `pending: Map<string, PendingReply>` instead of a queue, and route each reply by its token. `Map` get/set/delete are single operations; on the owner thread there is no concurrency question at all. This also buys **safe per-request timeouts**: an expired token can be deleted and its late reply dropped by token-miss, without poisoning anything else.
- **Server pushes:** a frame whose type is "notification" has no pending entry. With ids/types you can dispatch pushes to a separate handler; with bare FIFO you cannot distinguish a push from a reply, and the first push desynchronises every following match. If pushes exist, they must be in the frame format — design the protocol for them before sharing it.

## Errors, timeouts, and desync

| Failure | Detection | Policy (design it, then write it down) |
| --- | --- | --- |
| Connect refused / timed out | `"error"` (`ECONNREFUSED:`, `ETIMEDOUT:` prefixes) then `"close"` | Sync factory: fail pending, mark dead, replace lazily. Async factory: factory rejects, waiters reject, next call retries |
| Connection drops mid-request | `"error"` / `"close"` | `failConnection`: reject **all** pending on that connection (their replies will never be attributable), remove from rotation, close the socket |
| Oversize length prefix | `readUInt32BE` > `MAX_PAYLOAD` | Desync: fail the connection. Do not buffer-and-hope |
| Unsolicited reply (FIFO empty) | `onReplyFrame` with empty queue | Desync: fail the connection (peer violated the contract, or a timeout already consumed the slot) |
| Per-request timeout | Your timer racing the pending entry | **Without ids: timeout poisons the FIFO** — the late reply would be matched to the *next* request. Correct move: tear the connection down (reject all pending, replace). With ids: delete the token, drop the late reply on token-miss |
| Slow peer / write pressure | `write` returns `false`; pending queue length | Reject new work at the in-flight bound with a legible error; do not queue unboundedly |

The timeout row is the one that surprises builders raised on id-based protocols (HTTP/2, Redis pipelines with tokens): on a bare FIFO connection, *a timeout is a connection failure*, not a request failure. Budget for connection replacement in the pool head — dead connections leave the rotation, and a later request may lazily dial a replacement (dialling is owner-thread work; a replacement's connect completes as events, so requests that pick a still-connecting connection rely on pre-connect write queueing, or the pool waits on `readyPromise` for fresh connections).

Pool-level policy beyond one connection: cap *total* pool size, cap *in-flight per connection*, and decide whether `disconnect()` (the `quit` goodbye) drains (wait for pending, then close) or hard-closes (reject pending immediately). Hard-close is the honest default for a goodbye verb; drain is a feature, not a side effect.

## Worker-local handles, shared pool: what 20 loops actually get

With `shared: true`, twenty loops calling `createClient` with the same canonical key receive twenty handles onto **one** `EchoPool` — built once, on its owner thread, however simultaneous the calls. Each loop's `await client.request(...)` resumes on its own loop with its own reply, because the runtime routes each forwarded call's completion home while your FIFO routes each *reply* to its *request*. Those are two different matchings and both must be right:

| Matching | Owner | Failure symptom if wrong |
| --- | --- | --- |
| Forwarded-call completion → caller's loop | Runtime | A loop resumes with a neighbour's result |
| Reply frame → pending request | Your protocol (FIFO/token) | A caller receives a reply to somebody else's request — correct bytes, wrong owner |

The second row is why the hammer test below exists. It is also why global counters/caches per loop stay islands (module state is per-loop) while the pool is legitimately one: the sharing is exactly the pool, nothing else.

## Testing strategy

A shared protocol client is testable precisely because its promises are checkable: connection counts at the server, token-correct replies under concurrency, and behaviour at the failure edges.

1. **Count connections at the server.** Run a `createTcpServer` test peer that increments a counter on `"connection"`. Bring up N loops (or N workers) each calling `createClient(..., { shared: true })` with the same key, issue one request each, then assert the server saw exactly `poolSize` connections — not N × poolSize. This is the factory-once / single-init assertion, and it is the cheapest test that catches a broken key (non-canonical spelling → duplicates) or an accidental `create` instead of `getOrCreate`.
2. **Hammer with unique tokens.** Each of W workers issues many concurrent requests whose payloads embed a unique token (`"w3-req17:<random>"`); the test server echoes the framed payload back. Assert every caller receives **its own** token back — never a neighbour's. Run it long enough that coalescing and splitting both occur (large-ish payloads, high concurrency), because matching bugs hide in chunk-boundary luck.
3. **Terminate mid-request.** Workers `terminate()` while requests are in flight. Assert: surviving workers' requests still complete correctly; the terminated worker's late reply is dropped, never misdelivered to a survivor (FIFO positions belonged to the dead worker's entries — drain or fail them via the connection failure path, and confirm survivors' tokens still match). Also assert the pool itself survives while any handle is held.
4. **Failure then retry.** Point `createClient` at a dead port with the async factory: creation rejects for all concurrent waiters. Start the server, call again: creation now succeeds with no cached failure. (Runtime contract: failures are evicted, never cached — your test proves your factory plugs into it honestly.)
5. **Different-key independence.** Two ports (or two hosts) → two pools: server-side counts show separate connection sets, and shutting one down (`quit`/`release` of its last handle) leaves the other serving.
6. **Release accounting.** All handles released → pool destroyed (server sees its connections close). One handle released early → pool survives. Double-release is a no-op.

Test at the seam you own: frames and FIFO inside the connection are unit-testable without sockets (feed byte strings, assert matches — split at every offset, including inside the header); the pool's scheduling, timeout, and replacement policies are integration tests against a loopback server. Keep the loopback server *in the test harness*, not in the package — the package's public surface is `createClient`, and tests that reach past it into pool internals will ossify the internals.

## Common pitfalls

1. **Writing from the caller's thread.** Any design where application code (or an adapter) touches the socket directly reintroduces the foreign-loop crash. Sockets live inside `T` methods; adapters compose forwarded calls and `release()` only.
2. **An `await` between enqueue and write.** The pairing must be one synchronous stretch on the owner thread, or FIFO order and wire order diverge.
3. **Chunk = message thinking.** Split headers, split payloads, coalesced replies — the accumulator loop handles all three; anything less is a heisenbug calibrated to load.
4. **Per-request timeout on a FIFO connection without teardown.** The late reply gets matched to the next request. Timeout ⇒ fail the connection (or adopt ids).
5. **Unbounded pending queue.** A slow peer becomes unbounded in-process memory. Bound in-flight per connection and reject fast with a legible error.
6. **Registering a second `"data"`/`"error"` handler.** It replaces the first. One handler per event, funnelling into connection state.
7. **Tuning in the key.** `poolSize` in the key forks the pool per distinct size — the exact fan-out sharing exists to prevent.
8. **Sync factory pretending readiness.** If creation must mean "server reachable", use the async factory and await the handshake; a sync factory shifts connect failure into request-path failure, which is only honest if that path is built.
9. **Treating `write` returning `false` as loss.** Bytes are queued; `false` is flow control. The failure it warns about is *your* unbounded queue, not the socket.
10. **Forgetting `release()` before a loop/thread exits.** Handles held by an exited thread leak their claims until process exit; release (or `close()`) on every exit path.

## Recap

1. Wrap the socket in your own class (bare std socket methods do not forward in v1); the pool head is `T`, connections are internal owner-thread state, handles are worker-local.
2. Foreign-loop writes crash/wedge — the socket is born and written only on the owner thread; enqueue+write stays synchronous so wire order equals FIFO order.
3. Frame with BE32 + accumulator loop, guard oversize, copy remainders. Match replies FIFO (or by token, with ids). Timeout without ids means teardown, not retry.
4. Canonical key: host:port in, `poolSize`/timeouts out, host case normalised. Sync factory = fast creation, late failure; async factory = proven readiness, shared rejection and clean retry.
5. Prove it at the server: connection counts, token-matching hammer, terminate-mid-request, failure-then-retry, different-key independence.

## Next step

[One child process, many workers](./child-process-coordinator.md) — the same owner-thread pattern with no package at all: a coordinator class owns one spawned process and its job queue, and every worker submits through its own handle.
