---
title: "The request object"
---
## Definition

`req` is the visitor's form, already filled in by the server before your handler runs. The server split the request into labeled parts so you never parse raw text yourself:

- The **verb** and the **address** (two plain strings).
- Three **Maps** (name → text dictionaries): the route's blanks, the question-mark notes, and the headers.
- The **body** (`body`), streaming in as chunks arrive — next page.
- **Desk facts**: who knocked, how, and which route matched.

This page walks the fields one by one. Every field is a plain read (`req.method`), no calling needed, except the body readers on the next page.

## `req.method` — the verb, exactly as sent

```ts
console.log(req.method); // "GET", "POST", "PUT", "DELETE", "PATCH", "HEAD", "OPTIONS", ...
```

Upper-case, as received. Your routes already matched on it; reading it again is for logging, branching inside an `any`/`all` handler, and echo endpoints.

## `req.path` — the address without the question

```ts
// knock: GET /users/42?tab=posts
console.log(req.path); // "/users/42"
```

The server splits the `?` off before dispatch. `req.path` never contains a query string. Inside a mounted Router, `req.path` is the stripped remainder (see [routing](../01-routing/03-router-sub-apps-and-chains.md)); `req.originalUrl` keeps the full address.

Worth knowing: comparing `req.path === "/teapot"` works without any type annotation in CP3 handlers — the field type is known to the compiler. (An old test fixture exists purely to pin this; unannotated comparisons are safe.)

## `req.params` — the route's filled blanks

```ts
app.get("/users/:uid/posts/:pid", (req, res) => {
  res.text(req.params.get("uid") + "/" + req.params.get("pid"));
});
```

A fresh `Map<string, string>` per matched route, filled from the pattern's captures in order. A name the winning route never captured reads as missing — guard with `?? "fallback"` when absence is possible.

## `req.query` — the notes after the question mark

```ts
// knock: GET /search?q=cp3&page=2
console.log(req.query.get("q"));    // "cp3"
console.log(req.query.get("page")); // "2"
```

Everything after `?`, split into name/value pairs. Values are text (`"2"`, not the number 2) — convert when you need arithmetic, using the conversions from the [text chapter](/standard-library/20-text/). Repeated names keep the last value in this Map view.

## `req.headers` — the headers

```ts
console.log(req.headers.get("content-type"));
console.log(req.headers.get("x-probe"));
```

A `Map<string, string>` with **lower-cased names** (the server lower-cases on fill). Always ask lower-case. For the friendly case-insensitive read, use `req.get("Content-Type")` / `req.header("content-type")` from [page 3](./03-request-helpers.md) — they return `""` when absent.

Two header facts worth internalizing:

- Headers are pre-parsed for you: no splitting lines, no case folding homework.
- `req.headers` is a plain Map, not the fetch-side `Headers` object. If your handler code needs duplicate-aware header walking, it is not available here — the server already combined the header block into the Map.

## `req.cookies` and `req.signedCookies` — remembered notes

- `req.cookies`: `Map<string, string>` parsed from the `Cookie` header (the visitor's saved notes). Empty when no cookie arrived.
- `req.signedCookies`: the *verified* subset — only cookies whose signature checks out against your secret (see the [cookies section](../05-cookies/index.md)). Tampered signed cookies are omitted here but remain visible raw in `req.cookies`. Empty when no secret is configured.

## Desk facts: `req.ip`, `req.protocol`, `req.route`, `req.baseUrl`, `req.originalUrl`

- **`req.ip`** — the remote address as text (IPv4 or IPv6, as the OS reports it). With trust-proxy settings it may be rewritten to the first untrusted hop (page 3 and the [settings page](../07-errors-settings-and-config/03-settings-trust-proxy-and-views.md)).
- **`req.protocol`** — `"http"` or `"https"`: the scheme this request arrived over. With `trustProxy` on (config) or a `"trust proxy"` setting, a forwarded-proto header from a trusted proxy chain decides instead (left-most hop).
- **`req.route`** — the matched route's pattern text (for example `"/users/:id"`), set when a route matches; `""` before any match. (Inside middleware that runs before routing routes, it is still `""` — a frequent "why is route empty?" answer.)
- **`req.baseUrl`** — the mount prefix accumulated so far (`""` at the top level; `"/api"` inside a mounted Router).
- **`req.originalUrl`** — the full address as received, query string included where the server captured it. At the top level of a plain app this is the complete target; header-only router state maintains it under mounts.

## When each field is filled

Timing matters for middleware authors:

- **Before any handler runs** (filled on arrival): `method`, `path`, `query`, `headers`, `cookies`, `ip`, `protocol` (subject to trust-proxy resolution), `originalUrl`.
- **At match time** (per route): `params` (fresh Map), `route`.
- **By mounts** (during tray dispatch): `baseUrl`, stripped `path`.
- **By body parsers** (middleware, page 2): the canonical parsed form the buffered readers (`req.text()` / `req.json<T>()`) then see; `req.body` itself is always the body stream.

So a logging middleware registered first can safely print method/path/query/headers/ip, but `req.route` and `req.params` belong to *after* the match. Print them in a later middleware or in the handler itself.

## `req.app`

`req.app` returns the server handling this request (a value sharing the server's state). Its readout `req.app.path()` is the mount prefix of the sub-app whose route is running — the reliable way to ask "which app am I inside?" from deep handler code. On a hand-built request with no bound server, a fresh default server answers instead of crashing. The [routing page](../01-routing/03-router-sub-apps-and-chains.md) shows it in the sub-app example.

## Common pitfalls

1. **Asking header Maps in mixed case.** Lower-case always on the server side (`"content-type"`).
2. **Expecting `req.path` to include `?query`.** It never does; use `req.query` or `req.url` (page 3).
3. **Reading `req.route` in early middleware.** Empty until a route matches.
4. **Treating query values as numbers.** They are strings; convert explicitly.
5. **Assuming `req.params` survives across routes.** Fresh Map per match.

## Next step

[Reading the body](./02-reading-the-body.md) — the body that came with the request.
