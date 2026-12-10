---
title: "Form and raw bodies"
---
## Definition

The other parsers:

- **`urlencoded()`** — for HTML-form bodies (`application/x-www-form-urlencoded`): `name=ada&city=paris`. It becomes named fields downstream readers see as canonical JSON.
- **`raw(options?)`** — for binary bodies (`application/octet-stream`). It leaves the bytes byte-for-byte and enforces its size limit; handlers read the body back with `req.text()` or the `req.body` stream.
- **`multipart(options?)`** — for file uploads (`multipart/form-data`). It parses text fields and file parts into a cached `FormData` (below).

Both obey the family rules (kind gate, pre-parse limit, direct refusals) from the section index. The interesting teaching on this page is `urlencoded()`'s two grammars.

## `urlencoded(options?)` — form bodies, two grammars

```ts
import { createServer, urlencoded } from "std/network";

const app = createServer();
app.use(urlencoded());                 // extended (bracket) grammar — the default
// app.use(urlencoded({ extended: false }));  // flat grammar
```

A form body is `key=value` pairs joined by `&`, with `+` meaning a space and `%XX` escapes for special bytes. The two grammars differ in how *keys* unfold:

### Extended grammar (default, `extended: true`): brackets build structure

```text
user[name]=ada&user[city]=paris&tags[]=a&tags[]=b&ids[0]=7
        │
        └─ becomes nested fields: user → { name: "ada", city: "paris" },
           tags → ["a", "b"], ids → ["7", ...] (indexed)
```

- Bracket segments nest objects (`a[b][c]`), `a[]` appends to an array, `a[0]` indexes a position.
- Safety bounds (the `qs`-style subset CP3 implements): nesting depth 5, array index limit 20, at most 1000 parameters per body. Deeper/wider structures are truncated/dropped rather than built — abuse-shaped bodies cannot grow unbounded structures.
- Every leaf value is a **string** (`"7"`, never the number 7). Repeated plain keys become arrays. A scalar that later needs to become an object is dropped (first shape wins per key path).
- Decoding: `+` → space, then percent-decoding; malformed `%` sequences stay literal (never throws — undecodable input stays as written).

### Flat grammar (`extended: false`): keys are literal

```text
user[name]=ada&a=1&a=2
        │
        └─ keys exactly as written: "user[name]" → "ada"; repeated "a" → ["1", "2"]
```

- Keys are taken verbatim (brackets and all); duplicates collect into arrays in arrival order.
- This is the Node `querystring` behavior — the right choice when your clients send flat forms and brackets are *data*, not structure.

### Shared behaviors

- **Kind gate:** only `application/x-www-form-urlencoded` (parameters stripped, case ignored).
- **`limit`:** same forms and 0-means-unlimited rule as `json()` (default `"100kb"`); over-limit → terminal 413 `request entity too large` before parsing.
- **`type`:** exact media type override or `"*/*"`.
- **Storage:** like JSON, the parsed fields are stored back as canonical JSON text; downstream `req.text()` / `req.json<T>()` read that canonical spelling (not the wire form). `__proto__` appears as an ordinary field name (the value tree has no prototype chain to pollute) — and, by the same token, treat parsed form values as untrusted data everywhere downstream.

## `raw(options?)` — binary bodies, untouched

```ts
app.use(raw());                          // minds application/octet-stream
app.use(raw({ limit: "10mb", type: "*/*" }));
```

- **Kind gate:** `application/octet-stream` by default; `type` overrides (exact type or `"*/*"`).
- **Effect:** bytes preserved exactly; its work is gate-keeping — kind check plus the **413 size refusal** (`request entity too large`) over `limit`. Handlers read the body with `await req.text()` (bytes as string — exact for text-shaped binary) or the `req.body` stream.
- Typical pairing: a mounted `raw()` in front of an upload endpoint whose handler stores `await req.text()` bytes via the file system chapter, with the parser limit as the size fence (or the global `bodyLimit` — pick one gate deliberately; see the body-limit page).

## `multipart(options?)` — file uploads

```ts
import { createServer, multipart } from "std/network";

const app = createServer();
app.use(multipart());                          // minds multipart/form-data
app.use(multipart({ limit: "10mb" }));         // tuned instance (pick one)

app.post("/upload", async (req, res) => {
  const form = await req.formData();           // the cached parse
  const f = req.file("doc");                   // std/data File; name "" when absent
  res.text(`${f.name}:${f.size}:${f.type}`);
});
```

- **Kind gate:** any `multipart/*` body (the boundary parameter may be quoted or a bare token; preamble before the first boundary and epilogue after the closing boundary are ignored).
- **Effect:** awaits the completed body, then parses collect-then-parse (the whole body is in memory — the `limit`, default `"100kb"`, is the fence; raise it for real uploads). Text parts become string entries; parts carrying a `filename` become file entries: `req.file(name)` answers a std/data `File` with `name` = filename, `type` = the part's `Content-Type` (`application/octet-stream` when the part omits it), `size` = byte count, and `lastModified` **0** (no upload timestamp exists on the wire). At most 1000 parts are collected.
- **Storage:** the raw multipart bytes stay in the body buffer (`req.text()` still sees the wire form); the parsed `FormData` lives in the request's form slot, read by `await req.formData()` (cached — repeatable) and the synchronous `req.file(name)`. There is no separate `req.files()` API: `formData()` entries cover files (`get`/`getAll`/`entries`).
- **Refusals:** over `limit` → terminal **413** `request entity too large` (enforced during accumulation); a multipart body with no usable boundary → terminal **400** `invalid multipart body`.
- **On demand without middleware:** `await req.formData()` also parses a completed multipart (or urlencoded) body by itself — the middleware is the pre-parse habit, not a prerequisite. `req.file(name)` before completion, or for an absent field, answers the empty-File sentinel (`name === ""`).

## Shared options, collected (all five parsers)

| Option | Applies to | Default | Meaning |
| --- | --- | --- | --- |
| `limit` | all | `"100kb"` | byte ceiling; number = bytes, string = units (`b/kb/mb/gb/tb/pb`, 1024-based, decimals ok); ≤ 0 = unlimited |
| `type` | all | parser's kind | exact media type to mind, or `"*/*"` for any |
| `strict` | `json` only | `true` | object/array top level required |
| `extended` | `urlencoded` only | `true` | bracket grammar on; `false` = flat keys |

Unknown limit strings throw at setup (fail at boot, not per request). An options key outside a parser's row is a compile-time diagnostic (the known-key tables are per-parser; `inflate`/`verify` keys, borrowed from framework folklore, are recognized as *unsupported* names rather than silently accepted — there is no gzip-body inflation (the build links the HTTP stack without zlib request inflation; packed uploads arrive packed) and no raw-body verify hook).

## Extended vs flat grammar: selection criteria

Extended matches what modern form libraries emit (`user[name]`, `tags[]`) and is the right default for browser forms. Flat matches hand-built querystring posts and APIs that treat keys as opaque strings. The failure mode is symmetric and silent: parse a bracketed post with flat mode and your handler finds a literal `"user[name]"` key; parse a flat post with extended mode and keys sprout structure you did not expect. Decide from the *sender's* grammar, and pin it in code review next to the `app.use` line.

## Canonical storage, again (form edition)

As with JSON, a successful urlencoded parse rewrites the stored body as canonical JSON. Reading `req.text()` downstream therefore yields JSON text, and the double-parse guard skips re-parsing when the stored body already looks like JSON (`{`/`[`). If your handler needs the *wire* form text, read it before any parser rewrites it — i.e., do not install `urlencoded()` on that route and use `req.text()` + your own decoding, accepting the typing work yourself.

## Common pitfalls

1. **Wrong grammar for the sender.** Brackets sent, flat parsed (or reverse): keys arrive shaped wrong, silently. Match the sender.
2. **Expecting numbers from form values.** All leaves are strings. Convert (text chapter) where arithmetic matters.
3. **`limit: 0` meaning "refuse all".** It means unlimited here (deviation, documented on page 1).
4. **Expecting gzip request bodies to auto-inflate.** They do not below the parser layer; packed uploads stay packed.
5. **Reading wire bytes after parsing.** Canonical JSON instead. Decide the raw need before installing the parser.
6. **Trusting `__proto__`-shaped fields downstream.** They are ordinary data here — still untrusted input; validate like any other.

## Next step

[Errors, settings, and config](../07-errors-settings-and-config/index.md) — the 500 path, `onError`, and the `createServer({...})` surface.
