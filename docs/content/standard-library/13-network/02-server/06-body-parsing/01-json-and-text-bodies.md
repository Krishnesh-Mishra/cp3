---
title: "JSON and text bodies"
---
## Definition

Two of the four parsers live here:

- **`json()`** — for JSON bodies. It parses the buffered text into a JSON value before your handler runs, so the handler reads `req.body` instead of raw text.
- **`text()`** — for plain-text bodies. It confirms the body is text-shaped and leaves the bytes exactly as they are; handlers read them via `req.body` / `req.text()`.

Both share the family rules from the section index: kind gate first, size limit before parsing, direct 400/413 refusals.

## `json(options?)` — the JSON parser

```ts
import { createServer, json } from "std/network";

const app = createServer();
app.use(json());                                  // defaults: limit "100kb", strict
app.use(json({ limit: "1mb", strict: false }));   // tuned instance (pick one per app in practice)

app.post("/users", (req, res) => {
  const body = req.body;   // the parsed JSON value
  res.json({ ok: true });
});
```

### Options

- **`limit`** — the size ceiling for this parser. A byte count (number) or a size string (`"100kb"` default, `"1mb"`, `"512b"` — 1024-based units `b/kb/mb/gb/tb/pb`, decimals allowed, case-insensitive; garbage text throws at setup). Checked against the buffered size **before** parsing. `0` or negative means *unlimited* (a deliberate deviation from the framework this mirrors, which rejects non-positive limits — spell "no limit" as 0 knowingly, or omit the gate and rely on `bodyLimit`).
- **`strict`** (default `true`) — top-level shape discipline: only objects and arrays are accepted as whole documents. A bare scalar (`42`, `"hi"`, `true`, `null`) as the entire body is refused in strict mode. Set `strict: false` for APIs whose legitimate bodies are scalars.
- **`type`** — override the minded kind: an exact media type string, or `"*/*"` to mind every body. Default: `application/json` plus any `application/*+json`.

### Behavior, precisely

- **Kind gate:** only `application/json` and `*+json` types are touched (parameters stripped, case ignored). Everything else passes through.
- **Empty body** (or whitespace-only) parses to `{}` — an empty object value, not an error. Handlers can rely on "no body" reading as an empty object.
- **Malformed JSON** → terminal **400** with body `invalid JSON: <underlying parser message>`. Chain stops; `onError` not consulted.
- **Strict violation** → likewise a terminal 400.
- **Over the limit** → terminal **413** `request entity too large`, checked *before* any parsing effort.
- **Success:** the parsed value is stored back (canonical JSON text — number spellings normalize, e.g. `1e2` becomes `100`; downstream `req.text()` returns that canonical spelling, and `req.json<T>()` still works on it — see the request section's body page for the full consequences).

### The namespace spelling

`webserver.json(...)` (via the default/namespace import spelling) lowers identically. Named-import `json(...)` is the documented habit on this page.

## `text(options?)` — the plain-text parser

```ts
app.use(text());                          // minds text/plain
app.use(text({ limit: "64kb", type: "*/*" })); // any kind, still byte-preserving
```

- **Kind gate:** `text/plain` by default (your `type` overrides).
- **Effect:** the body is left byte-for-byte; `req.body` reads as the raw string value and `req.text()` returns the original body. The parser's real work is its **limit enforcement** (413 `request entity too large` over `limit`, same as JSON) — a size gate for text endpoints that want the parser's refusal shape instead of `bodyLimit`'s.
- Same `limit` forms and `0`-means-unlimited rule as `json()`.

## Errors answer directly (and why)

Framework folklore says parser errors flow to error middleware via `next(err)`. CP3's parsers instead **answer the request themselves** (400/413 terminal, chain stops, `onError` skipped). The reason is routing honesty: a malformed client body is a *client* error (400), and CP3's dispatcher would otherwise report any thrown failure as a server 500 — lying about whose fault it was. The structured error value (status + machine code such as `EBADJSON`/`ELIMIT` + message) exists at the runtime level for a future `next(err)` wiring; from CP3 source today, plan on: *parser refusals are final answers with those exact shapes.* If your API wants prettier refusal bodies, gate with your own early middleware (read the buffered text, measure, answer) instead of the parser's errors — the body-limit page shows the shape.

## Canonical storage and the double-parse guard

After a successful parse, `req.body` re-parses from the canonical stored text on each read (one body slot, no separate parsed-value field). Two consequences: (1) there is no raw-wire-bytes recovery — never verify signatures or hashes over `req.text()` downstream of `json()`; (2) running `urlencoded()` after `json()` is guarded heuristically (a stored body starting with `{` or `[` is skipped rather than re-read as form text). Register each parser once, in kind order, and both corners stay theoretical.

## Common pitfalls

1. **Expecting `onError` to catch parser 400s.** It never sees them — the parser answered. Shape refusals yourself if needed.
2. **`limit: 0` expecting "refuse everything".** Here 0 means unlimited. Use a tiny positive limit for a tight gate.
3. **Strict-mode surprise on scalar bodies.** `strict: false` for scalar-legit APIs.
4. **Hashing/signing `req.text()` after parsing.** Canonical, not wire, bytes.
5. **Installing two `json()` parsers.** The second re-parses canonical text harmlessly but pointlessly; one parser, tuned once.
6. **Forgetting the kind gate.** A `text/plain` body sails past `json()` untouched — `req.body` then holds raw text, not an object. Check content types in debugging.

## Next step

[Form and raw bodies](./02-form-and-raw-bodies.md) — `urlencoded()` brackets, flat mode, and `raw()`.
