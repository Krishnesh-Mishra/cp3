---
title: "Streaming, flush, and files"
---
## Definition

Some answers are too big, too slow, or too endless to assemble before sending. **Streaming** slides the body under the door page by page:

1. `res.write(piece)` — slide one piece (the first write also sends the head: status line and headers).
2. `res.flush()` — push whatever is buffered *right now* to the visitor (important for live feeds).
3. `res.end()` — close the body: no more pieces.

Set any headers (`Content-Type`, status) **before** the first write — after the head is sent, the headers are finalized. That single ordering rule explains most streaming bugs.

## The streaming trio, slowly

```ts
app.get("/stream", async (req, res) => {
  res.header("Content-Type", "text/plain");
  res.write("chunk1");
  res.write("chunk2");
  res.end();
});
```

- `write` accepts a `string` or a `Buffer`. Pieces go out in call order.
- The first `write` commits the head (status + headers as prepared so far).
- `end()` finishes a chunked response. If you never call it, the visitor waits for a body that never closes — the classic streaming hang. (An async handler that simply returns without `end()` leaves the stream open; the framework does not auto-close half-written streams for you.)
- Terminal-before-streaming rule still applies: once you `write`, `text()`/`json()`/`send()` no longer start a new answer.

## `res.flush()` — push now, not later

```ts
app.get("/live", async (req, res) => {
  res.write("event: one\n\n");
  res.flush();            // visitor sees "one" immediately
  await sleep(1000);
  res.write("event: two\n\n");
  res.flush();
  res.end();
});
```

Without `flush`, small writes may sit in buffers waiting for company — fatal for server-sent events and live logs (the test suites pin timed chunks arriving in order *because* flush pushes them). With compression middleware installed, `flush` also pushes pending compressed bytes (see the [compression page](../04-middleware/01-compression.md), streaming section).

**The cost honesty box:** every flush tends to produce extra wire framing and worse compression ratios (each push restarts encoder rhythm). Flush when a human/machine is waiting on that piece; do not flush in a tight loop "just in case."

## `res.sendFile(path)`: sending files from disk

```ts
app.get("/page", (req, res) => {
  res.sendFile("page.html");
});
```

- Terminal: streams the file's bytes with a content type inferred from the file extension.
- A **missing file answers 404** with a short text body — never a crash, never a stack trace.
- Paths are yours to manage: `sendFile` serves exactly the path you give (relative to the working directory). The *static middleware* ([page](../04-middleware/03-static-files.md)) is the guarded, directory-bound sibling; `sendFile` is the direct tool for one known file.

## Rendering templates: `res.render(view, locals?)`

```ts
app.get("/view", (req, res) => {
  res.render("hello");
});
```

`render` is terminal (`text/html` answer, first terminal wins). What it produces depends on view configuration — the views directory and any registered engine, set via `createServer({ views })` or `app.set("views", dir)` / `app.engine(ext, fn)`. With **no engine registered**, it serves the file `views/<view>.html` as-is; with an engine, the engine's return value is sent. Locals merging order is `app.locals` under `res.locals` under your render options. The full story (engines, locals bags, `app.render` returning a string) lives in the [settings and views page](../07-errors-settings-and-config/03-settings-trust-proxy-and-views.md).

## HEAD answers and bodyless statuses

- A **HEAD** request runs your handler like a GET, but no body bytes are sent (your headers — including any `Content-Length` you set — still go out). Writing a body in a HEAD handler is harmless; it is simply not transmitted.
- **Bodyless statuses** (204, 205, 304, and 1xx) send no body even if you write one — and the compression middleware likewise leaves them alone. If your handler writes a body under 204 and the visitor sees none, the status did that, correctly.
- **206 Partial Content**: `res.text(data, 206)` with a `Content-Range` header you set yourself is how range answers are built; `req.range(size)` (request page 3) parses what the visitor asked for. Compression deliberately skips 206 and any response carrying `Content-Range` (a slice must not be re-packed).

## Streaming under compression

With compression installed, your `write`/`flush`/`end` calls feed an encoder filter: writes become encoder input, flush becomes a sync-flush of pending output, end finishes the stream. Two consequences: (1) set `Content-Type` before the first write or the default filter cannot judge compressibility (it reads the header at head time); (2) an unknown-length stream can start compressing with its first write even before the threshold is reached — the threshold guards *known* sizes. Full details: [compression, streaming deep-dive](../04-middleware/01-compression.md).

## Common pitfalls

1. **Headers after first `write`.** Headers already sent. Prepare first.
2. **Forgetting `end()`.** The visitor waits forever; the connection lingers.
3. **No `flush()` in a live feed.** Pieces sit buffered; the "live" page looks dead.
4. **Flushing in a hot loop "for safety."** Framing overhead and ruined compression. Flush on events.
5. **Expecting `sendFile` to guard paths.** It serves what you name; sandboxing is the static middleware's job.
6. **Writing a body under 204 and debugging its absence.** Bodyless means bodyless.

## Next step

Middleware — the helpers that run *before* your handlers: [the middleware section](../04-middleware/index.md), starting with the flagship compression page.
