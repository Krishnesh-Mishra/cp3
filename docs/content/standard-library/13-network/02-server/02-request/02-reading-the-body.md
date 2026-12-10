---
title: "Reading the body"
---
## Definition

The **body** is the body that came with the request — the form data, the JSON document, the uploaded bytes.

One fact shapes everything on this page: **the server dispatches your handler at headers time, while the body is still streaming in.** Chunks land in a shared body buffer as they arrive. You have two doors into it, and they are exclusive (the same rules as fetch response bodies):

- **Stream it:** `req.body.on("data" | "end" | "error", ...)` fires chunk by chunk as bytes arrive.
- **Buffer it:** `await req.text()` / `await req.json<T>()` / `await req.formData()` wait for the body to complete, then read the whole buffer. The first buffered reader claims the body; a second reader (and any reader after the stream engaged) rejects.

Handlers that never read the body are fine: the server keeps draining it after dispatch. Body limits are enforced *during* accumulation now — an over-limit chunk refuses the request with 413 mid-upload (see [body limits](../04-middleware/04-body-limit.md)).

## `await req.text()` — the body as a string

```ts
app.post("/echo", async (req, res) => {
  const body = await req.text();
  res.text("you sent: " + body);
});
```

The workhorse. Always available, no middleware needed, for any content type. It resolves once the streamed body completes (immediately for an empty body), so the handler must be `async` (or return a promise). Reading is fetch-style: the first buffered reader claims the body, later readers reject, and reading after `req.body` streamed rejects — plan one reader per request (body parsers below read without claiming, so they compose with one downstream reader).

## `await req.json<T>()` — the body parsed as JSON, checked against T

```ts
interface EchoRequest {
  message: string;
}

app.post("/echo", async (req, res) => {
  const body = await req.json<EchoRequest>();
  res.json({ echo: body.message });
});
```

- `T` is **required**, same rule as fetch-side `json<T>()` and the [JSON chapter](/standard-library/09-json/): name the shape, get runtime validation against it.
- `T` may be `string`, `number`, or `boolean` (a bare JSON scalar body) or a reified interface shape.
- A malformed body or a shape mismatch **throws** inside your async handler. Uncaught, that throw becomes the server's 500 for this request only (the server keeps serving) — the [errors page](../07-errors-settings-and-config/01-errors-and-onerror.md) shows `onError` catching it properly. A well-mannered API validates and answers 400 itself instead of letting every bad body become a 500; the echo example in `examples/servers/echo-api` shows the shape (400 for an empty message, 500-path for malformed JSON left to `onError` — read its comments).

## `req.body` — the request body stream

```ts
app.post("/count", async (req, res) => {
  let total = 0;
  let ended = false;
  req.body.on("data", (chunk) => {
    total += chunk.length;
  });
  req.body.on("end", () => {
    ended = true;
  });
  while (!ended) {
    await sleep(5);
  }
  res.text("total=" + total);
});
```

`req.body` is the streaming handle (the same `FetchBodyStream` as fetch-side `response.body`): `on("data" | "end" | "error", ...)` and `cancel()`. Chunks arrive as they land; a handler that reacts to `"end"` must keep its promise pending meanwhile (the `while (!ended) await sleep(...)` shape above, or any awaited work) — a synchronously returning handler with no response yet lets the chain finish as a 404. Engaging the stream claims the body: buffered readers after that reject, and a buffered claim first makes later `"data"` subscriptions fail with an `"error"` event.

Honest mechanics, because they surprise people:

- The stream and the buffered readers share one accumulating buffer, so a stream attached late replays what already arrived (from the last delivered offset).
- After `json()`/`urlencoded()` parsing, the stored buffer is the *canonical* JSON text of the parsed value, and the stream (if attached after the parser) replays that canonical spelling. Downstream `req.text()` returns the canonical text too (numbers may be reformatted, e.g. `1e2` becomes `100`), and `req.json<T>()` still works on it. There is no raw-wire-bytes recovery after a rewriting parser, exactly like the web frameworks this mirrors.
- Text/raw parsers leave the bytes untouched. `multipart()` leaves the raw bytes in the buffer (so `req.text()` still sees the wire form) and caches its parsed FormData in a separate slot instead.

**Guidance:** pick *one* door per endpoint and teach your readers which: the `req.body` stream (chunk-wise processing), *or* one buffered reader (`await req.text()` / `await req.json<T>()` / `await req.formData()`), *or* a parser middleware plus one buffered reader downstream (the parser answers its own 400/413 and does not consume your claim). Mixing doors in one handler is asking for a mystery.

## `await req.formData()` and `req.file(name)` — uploads

```ts
import { createServer, multipart } from "std/network";

const app = createServer();
app.use(multipart()); // parse multipart/form-data before handlers

app.post("/upload", async (req, res) => {
  const form = await req.formData();
  const f = req.file("doc"); // std/data File; name "" when absent
  res.text(`${f.name}:${f.size}:${f.type}`);
});
```

- `await req.formData()` parses `multipart/*` or `application/x-www-form-urlencoded` bodies on demand (or returns the `multipart()` middleware's cached parse — cached reads stay re-readable). Any other content type rejects.
- `req.file(name)` is synchronous: it reads the cached parse, or parses an already-completed body on the spot; before completion it answers an empty `File`. A missing part likewise reads as an empty File (`name === ""`, `size === 0`) — optional `File` member access does not dereference in the generator yet, so the sentinel is the documented shape. File parts carry `lastModified` 0.
- Parsing is collect-then-parse: the whole body sits in memory before parsing (the parser's `limit` remains the fence). Preamble/epilogue bytes around the boundary are ignored; bodies are capped at 1000 parts.

## What a handler does NOT have

To keep expectations honest:

- **No raw socket access** from a handler. The stream/buffer abstraction is the surface; bytes beyond it belong to the [transport section](../../03-transport/index.md).
- **No second buffered read.** One reader claims the body (fetch rules): `await req.text()` twice rejects the second time, as does `text()` after `req.body` streaming started. (The multipart cache is the one repeatable read, above.)

## Ordering with parsers and limits

The reliable stack order for write endpoints:

1. **Body limit first** (config `bodyLimit` or `app.use(bodyLimit(...))`): refuse oversize bodies early with 413, before parsing work.
2. **Parsers next** (`json()` etc.): convert, answering 400/413 themselves on bad input.
3. **Handlers last:** stream `req.body` or use one buffered reader in peace.

The config form (`createServer({ bodyLimit: ... })`) installs the limit before everything else automatically; see [configuration](../07-errors-settings-and-config/02-create-server-configuration.md).

## Why the buffer is canonical JSON after parsing

The request object owns exactly one body buffer (text) plus the multipart FormData slot. Parsers therefore write their result back through that buffer as canonical JSON text (multipart writes its separate slot instead and leaves the bytes alone). Consequences worth knowing: number spellings normalize, key order is the parser's (preserved), downstream buffered reads see the canonical text, and a second urlencoded parse over already-canonical JSON is guarded heuristically (a body starting with `{`/`[` is skipped). None of this is visible unless you read the wire bytes after parsing — by design, there is no wire-bytes door left after a rewriting parser.

## Common pitfalls

1. **Forgetting `async` on a handler that awaits the body.** The read needs the promise form.
2. **Letting malformed JSON become a 500 by accident.** Either validate in the handler (answer 400) or install `json()` (it answers 400 for you).
3. **Mixing the stream and buffered doors in one handler.** Pick one per endpoint: stream `req.body`, or claim one buffered read.
4. **Expecting `req.text()` after `json()` to be the raw wire bytes.** It is canonical JSON. Do not route or hash raw bodies through a parser.
5. **Reading the body in a handler for a bodyless verb and panicking at `""`.** Empty buffer, empty string — normal.

## Next step

[Request helpers](./03-request-helpers.md) — the convenience shelf: headers by name, host math, ranges, content negotiation.
