---
title: "Socket options and back-pressure"
---
## Definition

Four server options and four client options govern TCP connection behavior. None of them change the meaning of the bytes transmitted; they govern capacity (the number of connections), time limits (the duration of permitted silence), and flow control (the response when one side writes faster than the other reads). This page documents each option in turn, then defines **back-pressure**: the `false` return value of `write()` that prevents a fast writer from overwhelming a slow reader.

## Server options: `createTcpServer({...})`

```ts
const server = createTcpServer({
  threads: 4, maxConnections: 1000, idleTimeout: 30000, maxWriteBuffer: 65536,
});
```

### `threads` — listener fan-out (not threads)

- **What it is:** number of listener handles (1…64; other values throw at construction). Default **1**.
- **The honest meaning:** with `n > 1`, CP3 creates `n` listener sockets on the **same** event loop, all bound to the same port with `SO_REUSEPORT`; the kernel load-balances accepts across them. Every accepted socket still runs on the one shared loop — handlers are **never concurrent**, connections never move loops.
- **This `threads` is unrelated to `createServer({threads})`** (which spawns real per-thread loops). Same word, opposite mechanics — the most reliable confusion on this page, named plainly so it happens here instead of in production.
- **Windows:** `SO_REUSEPORT` fan-out is unavailable in this backend, so `threads > 1` collapses to a single listener. Accepted, not an error — and on Windows it buys you nothing.

### `maxConnections` — the capacity ceiling

- **Default `0` = unlimited.** Above the cap, accepts are closed immediately (no `"connection"`, no error — peer sees a close/reset). A load-shedding valve, silent by design (server page).

### `idleTimeout` — silence is a closing reason

- **Default `0` = disabled.** Milliseconds with no data **in either direction** before the socket is closed with an `ETIMEDOUT` error. Any read or write rearms the timer (inactivity in both directions, one-shot per idle window).

### `maxWriteBuffer` — the back-pressure high-water mark

- **Default `65536` bytes. `0` = unbounded** (`write()` always returns `true`, `"drain"` never fires).
- The full story is the back-pressure section below.

## Client options: `connectTcp({...})`

```ts
const client = connectTcp({
  host: "127.0.0.1", port: 8080,
  timeout: 5000,          // connect deadline (default 10000; 0 = OS default)
  idleTimeout: 0,         // per-socket silence timeout (same meaning as server)
  maxWriteBuffer: 65536,  // same meaning as server
});
```

`host` (default `"127.0.0.1"` in the struct) and `port` (required in practice; 0 rejected) pick the door; the rest mirror their server twins for this one socket. Convenience spellings `connectTcp(host, port, timeout?)` and `new TcpSocket(host, port, timeout?)` cover the common case without the object.

## Back-pressure: the `write()` boolean

**Back-pressure** is the standard term for the condition in which one side writes faster than the connection drains, signaled by `write()` returning `false`. The mechanics are as follows:

1. `socket.write(data)` **always queues** your bytes (unless the socket is closed/ended — then it returns `false` and queues nothing, with an error event).
2. It returns `false` when queued-but-unsent bytes have **reached** `maxWriteBuffer`. `false` does not mean "rejected" — it means "queued, but stop adding more until drained."
3. When the queue falls **below half** the high-water mark after having reached it, `"drain"` fires **once**. Resume writing then.
4. With `maxWriteBuffer: 0`, the queue is unbounded, `write()` always returns `true`, and `"drain"` never fires — memory is your problem alone.

```ts
socket.on("data", (chunk) => {
  if (!socket.write(transform(chunk))) {
    socket.pause();   // stop reading more until the pipe drains…
  }
});
socket.on("drain", () => { socket.resume(); });  // …then resume
```

That pause-on-full / resume-on-drain loop is the canonical flow-control pattern: a fast peer cannot make your process buffer unboundedly, because *their* writes stop when *your* queue fills (you paused reading, their sends back up in their own queue). `bufferedBytes()` is the meter to log when tuning the mark.

Common back-pressure mistakes: ignoring the `false` and writing in a hot loop (memory grows without bound until the OS intervenes — the boolean exists precisely to prevent this); treating `false` as data loss (it is queued — only closed-socket writes drop); and setting `maxWriteBuffer: 0` on internet-facing connections "for speed" (you traded flow control for an out-of-memory option).

## Which options compose how

- Server options apply to **accepted** sockets (`idleTimeout`, `maxWriteBuffer` per connection); client options apply to **that** socket. Both sides can set their own marks; each connection end obeys its own.
- `maxConnections` counts **live accepted** sockets (increment on accept, decrement on close).
- `idleTimeout` on a socket you paused (not reading) still counts writes as activity — silence means *no bytes either way*, however you achieved it.

## What `threads` fan-out buys (and does not)

Multiple `SO_REUSEPORT` listeners on one loop spread *accept* work across kernel queues (accept-rate scaling) but change nothing about handler concurrency — every byte of every socket is still processed by the single loop thread. If your bottleneck is handler CPU, the answer is the HTTP server's per-thread loops (`createServer({threads})` pattern, different surface) or less work per byte — never this option. If your bottleneck is accept storms (thousands of short connections per second), fan-out plus `maxConnections` shedding is the honest lever. On Windows the fan-out collapses (previous section) — measure on your target platform, not from a blog post.

## Common pitfalls

1. **Reading TCP `threads` as thread count.** Listener handles on one loop; Windows collapses to one.
2. **Ignoring `write()`'s `false`.** Queue grows unbounded; memory dies “mysteriously.”
3. **Treating `false` as a failed write.** Queued — except on closed/ended sockets.
4. **`maxWriteBuffer: 0` unthinkingly.** Unbounded queue + no drain signals.
5. **Setting `idleTimeout` only on the server and wondering about client-side hangs.** Each end minds its own sockets; set both where silence must die.
6. **Expecting over-cap rejections to notify you.** Silent close by design; sample `connectionCount()` if you need visibility.

## Next step

[UDP](../02-udp/index.md) — when guaranteed delivery matters less than the next packet.
