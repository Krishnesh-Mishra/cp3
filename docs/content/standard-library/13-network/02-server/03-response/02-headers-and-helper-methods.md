---
title: "Headers and helper methods"
---
## Definition

Headers are the metadata attached to a message. The sending methods (previous page) write the body; the methods on this page write the notes: content kind, cache hints, download hints, links to sibling pages — plus cookies, which get their own section right after this one.

Most helpers are **chainable** (they return `res` and send nothing). Two are terminals: `download` sends a file as an attachment, and `format` picks a handler and runs it. `headersSent` is a read-only property telling you whether the head already left.

## Writing headers: `header`, `set`, `append`, `get`

```ts
res.header("x-chain", "yes");                 // one note
res.set("x-mode", "on");                      // same job, web-framework spelling
res.set({ "x-a": "1", "x-b": "2" });          // many notes, object literal
res.set(myMap);                               // many notes, a Map<string, string>
res.append("x-list", "second");               // add alongside any existing value
const seen = res.get("x-mode");               // read back ("" when missing)
```

Rules in plain words:

- `set` **replaces** the note of that name; `append` **adds** — an existing value becomes comma-joined (`"first, second"`). That joining applies to any header, including `Set-Cookie` through this helper (cookies set via `res.cookie` keep their own correct multi-line handling; prefer the cookie method for cookies).
- `get` reads the current pending value, `""` when absent — the handy way to check what an earlier helper (or you) already pinned.
- All of these are safe no-ops once the response is sent (they record into a finished response that is never sent).

## `res.type(t)` — declare the body's kind

```ts
res.type("json");            // application/json
res.type("html");            // text/html
res.type("text");            // text/plain
res.type("application/pdf"); // full media types pass through
res.text("payload");
```

`type` maps short extension words (`json`, `html`, `text`, `css`, `js`, and friends) to media types, and accepts full `type/subtype` strings verbatim. Setter only: with no argument it is an arity error (read it back with `res.get("Content-Type")`).

## `res.vary(field)` — "this answer depends on…"

```ts
res.vary("Accept-Encoding");
res.vary(["Origin", "Cookie"]);
```

`Vary` tells caches: "the same address can produce different bodies depending on this request note — do not serve a cached copy to a visitor whose note differs." Compression adds `Accept-Encoding` for you; call `vary` for your own axes (cookies, origin). Tokens compare case-insensitively, duplicates are not repeated, and `vary("*")` pins the header to `*` permanently (after which further `vary` calls are no-ops — the nuclear "never cache across anything" setting).

## `res.location(url)` — set `Location` without sending

```ts
res.location("/new");
res.status(302).end(); // or finish with any terminal call
```

Sets the `Location` header and returns `res`. Unlike `redirect`, it sends nothing by itself — pair it with whatever terminal ending you want. (For the one-call form, use `redirect` from the previous page.)

## `res.links(obj)` — sibling-page pointers

```ts
res.links({ next: "/items?page=2", last: "/items?page=9" });
res.text("items");
```

Appends a `Link` header with `rel` parameters: each entry becomes an angle-bracket URL followed by its relation name. Multiple calls append more links. Pagination and discovery headers without hand-writing punctuation.

## Files as attachments: `res.attach(filename)` and `res.download(path, filename?)`

```ts
res.attach("report.csv");     // Content-Disposition: attachment; filename="report.csv"
res.download("data/report.csv");            // that, plus the file's bytes sent
res.download("data/report.csv", "final.csv"); // your chosen download name
```

- `attach` only pins the disposition note (chainable).
- `download` is **terminal**: it pins the note and sends the file (like `sendFile`, next page). The download name defaults to the file's base name; non-ASCII names are not specially encoded (no `filename*` form).
- `attach` strips any directory part, keeping the base name — the same name handling as `download`'s default.

## `res.format(map)`: current behavior

```ts
res.format({
  "text/html": () => { res.text("<p>hi</p>"); },
  "application/json": () => { res.json({ hi: true }); },
  default: () => { res.text("fallback"); },
});
```

The idea: the visitor said which kinds it accepts (`Accept` header); run the matching callback. **Current limitation:** the response object alone carries no request, so true negotiation does not happen. The precise fallback rule is: if a `default` entry exists among several entries, `default` runs; otherwise the **first entry** runs. When the chosen key looks like a media type (`type/subtype`) and no content type is set yet, that key also becomes the `Content-Type`. In practice: use `format` for a simple either/or, and use `req.accepts(...)` (request page 3) when you genuinely need header-driven choice. Do not expect Accept-driven selection from `format` today.

## `res.headersSent` — has the head left?

```ts
if (res.headersSent) { /* too late to change notes */ }
```

A boolean read: `true` once any terminal write (or the first streaming write) has sent the head. The standard guard before late header edits in middleware.

## Cookies, in one paragraph (full section next)

`res.cookie(name, value, options?)` pins a `Set-Cookie` note and returns `res`; `res.clearCookie(name, options?)` expires one. Options (all optional): `maxAge` (**seconds** in CP3), `expires` (epoch milliseconds as a number, or a date string passed through), `path`, `domain`, `secure`, `httpOnly`, `sameSite` (`"strict"` / `"lax"` / `"none"` — string literal only), `signed`. The [cookies section](../05-cookies/index.md) teaches what each means and when to use it; this page only fixes the call shape.

## Unbound and finished responses

Helpers on a response that was never bound to a socket (a hand-built one), or after sending, are safe no-ops returning `res`; `get` reads `""`; `headersSent` reads `false` until actually sent. Terminals on a finished response are ignored. This forgiving behavior is deliberate: middleware can stamp headers defensively without checking state on every call.

## `Vary: *` semantics

Pinning `*` is stronger than any token list: it declares the response uncacheable *across requests altogether* (shared caches must revalidate every time). Once pinned, later `vary` calls do nothing — by design, since a weaker list would silently downgrade the declaration. Reach for it on per-user personalized answers; reach for tokens when only specific axes vary.

## Common pitfalls

1. **`append` on `Set-Cookie` via the header helper.** Comma-joining corrupts cookie lists. Use `res.cookie` for cookies.
2. **Expecting `res.type()` to read.** Setter only; use `res.get("Content-Type")`.
3. **Expecting `format` to negotiate.** It runs the first entry (see honesty box). Use `req.accepts` for real choice.
4. **Notes after send.** `headersSent` is your guard; prepare before terminals.
5. **`sameSite` from a variable.** It must be a string literal at the call site (compile-time checked).

## Next step

[Streaming, flush, and files](./03-streaming-flush-and-files.md) — sliding pages under the door, and sending whole files.
