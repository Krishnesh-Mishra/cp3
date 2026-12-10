---
title: "Body parsing"
---
## Definition

Your handler receives the incoming body as raw buffered text (`await req.text()`). **Body parsing** is the step that turns that raw text into a ready-to-use value *before* your handler runs:

- JSON text becomes a parsed JSON value.
- Form text (`name=ada&city=paris`) becomes named fields.
- Plain text stays text; binary stays bytes.

The parsers are **middleware**: register them with `app.use(...)`, and afterward handlers read the result as `req.body`. Each parser minds only its own kind of body (its content type); bodies of other kinds pass through untouched, so parsers compose in one line.

```ts
import { createServer, json, urlencoded } from "std/network";

const app = createServer();
app.use(json());          // application/json (+ *+json)
app.use(urlencoded());    // application/x-www-form-urlencoded

app.post("/items", (req, res) => {
  res.json({ ok: true }); // req.body now holds the parsed letter
});
```

## The four parsers

| Parser | Letter kind it minds | `req.body` becomes | Details |
| --- | --- | --- | --- |
| `json(options?)` | `application/json`, `*+json` | parsed JSON value | [JSON and text](./01-json-and-text-bodies.md) |
| `urlencoded(options?)` | `application/x-www-form-urlencoded` | parsed form fields | [Form and raw](./02-form-and-raw-bodies.md) |
| `text(options?)` | `text/plain` | the raw string (unchanged) | [JSON and text](./01-json-and-text-bodies.md) |
| `raw(options?)` | `application/octet-stream` | the raw bytes (unchanged) | [Form and raw](./02-form-and-raw-bodies.md) |

Shared options on every parser: `limit` (size ceiling, number of bytes or a size string — see the pages) and `type` (override the kind it minds, or `"*/*"` for any). `json` adds `strict`; `urlencoded` adds `extended`.

## Universal parser behaviors

1. **Kind gate.** A parser only touches bodies whose bare media type matches (parameters like `; charset=utf-8` and body case ignored). Mismatched bodies pass through with `next()`, untouched — exactly how the stack lets `json()` and `urlencoded()` coexist.
2. **Refusals answer directly.** A malformed body (400) or an oversize one (413) is answered by the parser itself, terminally. The chain stops; `onError` is **not** consulted (see the error discussion on page 1). Register parsers before handlers, obviously — and register your size gate (`bodyLimit`) before parsers when you want one firm ceiling (middleware section).

## Contents of this sub-section

1. [JSON and text bodies](./01-json-and-text-bodies.md) — `json()` (strict mode, limits, error shapes) and `text()`
2. [Form and raw bodies](./02-form-and-raw-bodies.md) — `urlencoded()` (extended brackets vs flat), `raw()`, and the shared limit/type options

And remember the typed alternative door from the [request section](../02-request/02-reading-the-body.md): `await req.json<T>()` needs no parser at all. Parsers earn their keep when many handlers want the *same* pre-parsed shape, or when raw `req.body` dynamism is the point. Next: [JSON and text](./01-json-and-text-bodies.md).
