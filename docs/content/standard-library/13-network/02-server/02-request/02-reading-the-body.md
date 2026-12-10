---
title: "Reading the body"
---
## Definition

The **body** is the body that came with the request — the form data, the JSON document, the uploaded bytes.

One fact shapes everything on this page: **the server buffers the whole body before your handler runs.** By the time `req` reaches you, the entire body is already sitting in the request's memory. There is no streaming request body to read piece by piece in CP3 today; `req.text()` and friends read from that ready buffer. Simple, predictable — and the reason body limits exist (an enormous body is held in memory before anyone can refuse it; see [body limits](../04-middleware/04-body-limit.md)).

## `await req.text()` — the body as a string

```ts
app.post("/echo", async (req, res) => {
  const body = await req.text();
  res.text("you sent: " + body);
});
```

The workhorse. Always available, no middleware needed, for any content type. The handler must be `async` (or return a promise) because the read is promise-shaped — although the buffer is already resident, the API is uniformly asynchronous so handler code reads the same way everywhere.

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

## `req.body` — the parsed value (after a body-parser middleware)

```ts
import { createServer, json } from "std/network";

const app = createServer();
app.use(json()); // parse application/json bodies before handlers

app.post("/users", (req, res) => {
  const body = req.body; // the parsed JSON value
  res.json({ ok: true });
});
```

`req.body` is plumbing from the **body parsers** ([body parsing section](../06-body-parsing/index.md)): `json()`, `urlencoded()`, `text()`, and `raw()` middleware convert the buffered body into a parsed value that later code reads as `req.body`.

Honest mechanics, because they surprise people:

- Without a parser middleware, `req.body` reflects whatever the raw buffer parses as — for a JSON-text buffer, its parsed value; for arbitrary text, the string. It never throws on read.
- After `json()` parsing, the stored body is the *canonical* JSON text of the parsed value. Downstream `req.text()` then returns that canonical spelling (numbers may be reformatted, e.g. `1e2` becomes `100`), and `req.json<T>()` still works on it. There is no raw-wire-bytes recovery hook, exactly like the web frameworks this mirrors.
- With no parser and an empty body, `req.body` reads as an empty object value. Text/raw parsers leave the bytes untouched, so `req.text()` keeps returning the original body.

**Guidance:** pick *one* door per endpoint and teach your readers which: either `await req.json<T>()` (no middleware, typed, throws on mismatch) *or* a parser middleware plus `req.body` (untyped dynamic value, parser answers its own 400/413). Mixing both in one handler is asking for a mystery.

## What a handler does NOT have

To keep expectations honest:

- **No streaming request body.** No chunk-by-chunk `req.body` stream on the server side today (contrast fetch-side `response.body`, which streams). The buffered model is total: whole body, in memory, before dispatch.
- **No raw socket access** from a handler. The buffered abstraction is the surface; bytes beyond it belong to the [transport section](../../03-transport/index.md).
- **No re-reading cost worries:** because the body is buffered, `req.text()` called twice returns the same string twice — the one-reader rule is a *fetch response* rule, not a server-request rule. (Body parsers that rewrite the buffer change what the second read sees — canonical text — which is the one caveat.)

## Ordering with parsers and limits

The reliable stack order for write endpoints:

1. **Body limit first** (config `bodyLimit` or `app.use(bodyLimit(...))`): refuse oversize bodies early with 413, before parsing work.
2. **Parsers next** (`json()` etc.): convert, answering 400/413 themselves on bad input.
3. **Handlers last:** read `req.body` or `req<...>()` readers in peace.

The config form (`createServer({ bodyLimit: ... })`) installs the limit before everything else automatically; see [configuration](../07-errors-settings-and-config/02-create-server-configuration.md).

## Why the buffer is canonical JSON after parsing

The request object owns exactly one body slot (text). Parsers therefore write their result back through that slot as canonical JSON text, and `req.body` re-parses on each read. Consequences worth knowing: number spellings normalize, key order is the parser's (preserved), every `req.body` read pays a re-parse, and a second urlencoded parse over already-canonical JSON is guarded heuristically (a body starting with `{`/`[` is skipped). None of this is visible unless you read the wire bytes after parsing — by design, there is no wire-bytes door left.

## Common pitfalls

1. **Forgetting `async` on a handler that awaits the body.** The read needs the promise form.
2. **Letting malformed JSON become a 500 by accident.** Either validate in the handler (answer 400) or install `json()` (it answers 400 for you).
3. **Mixing `req.body` and `req.json<T>()` doors in one handler.** Pick one per endpoint.
4. **Expecting `req.text()` after `json()` to be the raw wire bytes.** It is canonical JSON. Do not route or hash raw bodies through a parser.
5. **Reading the body in a handler for a bodyless verb and panicking at `""`.** Empty buffer, empty string — normal.

## Next step

[Request helpers](./03-request-helpers.md) — the convenience shelf: headers by name, host math, ranges, content negotiation.
