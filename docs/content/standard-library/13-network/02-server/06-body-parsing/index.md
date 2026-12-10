---
title: "Body parsing"
---
## Definition

Your handler receives the incoming body streaming in at headers time (the [request section](../02-request/02-reading-the-body.md) covers the stream and the buffered readers). **Body parsing** is the step that turns that raw text into a ready-to-use value *before* your handler reads it:

- JSON text becomes a parsed JSON value.
- Form text (`name=ada&city=paris`) becomes named fields.
- Multipart uploads become a `FormData` (text fields + file parts).
- Plain text stays text; binary stays bytes.

The parsers are **middleware**: register them with `app.use(...)`. Each parser awaits the completed body (without claiming it), registers its `limit` as the accumulation gate, parses, and stores the result for the handler's one buffered read (`await req.text()` / `await req.json<T>()` / `await req.formData()`). `req.body` itself is always the body *stream* — parsers do not change that spelling. Each parser minds only its own kind of body (its content type); bodies of other kinds pass through untouched, so parsers compose in one line.

```ts
import { createServer, json, urlencoded } from "std/network";

const app = createServer();
app.use(json());          // application/json (+ *+json)
app.use(urlencoded());    // application/x-www-form-urlencoded

app.post("/items", async (req, res) => {
  const body = await req.json<{ name: string }>(); // the parsed letter, canonical buffer
  res.json({ ok: true });
});
```

## The five parsers

| Parser | Letter kind it minds | Handler reads | Details |
| --- | --- | --- | --- |
| `json(options?)` | `application/json`, `*+json` | canonical JSON via `req.text()` / `req.json<T>()` | [JSON and text](./01-json-and-text-bodies.md) |
| `urlencoded(options?)` | `application/x-www-form-urlencoded` | canonical JSON via `req.text()` / `req.json<T>()` | [Form and raw](./02-form-and-raw-bodies.md) |
| `text(options?)` | `text/plain` | the raw string (unchanged) via `req.text()` | [JSON and text](./01-json-and-text-bodies.md) |
| `raw(options?)` | `application/octet-stream` | the raw bytes (unchanged) via `req.text()` | [Form and raw](./02-form-and-raw-bodies.md) |
| `multipart(options?)` | `multipart/*` | cached `FormData` via `req.formData()` / `req.file(name)` | [Form and raw](./02-form-and-raw-bodies.md) |

Shared options on every parser: `limit` (size ceiling, number of bytes or a size string — see the pages) and `type` (override the kind it minds, or `"*/*"` for any). `json` adds `strict`; `urlencoded` adds `extended`.

## Universal parser behaviors

1. **Kind gate.** A parser only touches bodies whose bare media type matches (parameters like `; charset=utf-8` and body case ignored). Mismatched bodies pass through with `next()`, untouched — exactly how the stack lets `json()` and `urlencoded()` coexist.
2. **Refusals answer directly.** A malformed body (400) or an oversize one (413) is answered by the parser itself, terminally. The chain stops; `onError` is **not** consulted (see the error discussion on page 1). Register parsers before handlers, obviously — and register your size gate (`bodyLimit`) before parsers when you want one firm ceiling (middleware section).

## Contents of this sub-section

1. [JSON and text bodies](./01-json-and-text-bodies.md) — `json()` (strict mode, limits, error shapes) and `text()`
2. [Form and raw bodies](./02-form-and-raw-bodies.md) — `urlencoded()` (extended brackets vs flat), `raw()`, `multipart()` uploads, and the shared limit/type options

And remember the typed alternative door from the [request section](../02-request/02-reading-the-body.md): `await req.json<T>()` needs no parser at all. Parsers earn their keep when many handlers want the *same* pre-parsed shape, or when the parser's own 400/413 refusals are the point. Next: [JSON and text](./01-json-and-text-bodies.md).
