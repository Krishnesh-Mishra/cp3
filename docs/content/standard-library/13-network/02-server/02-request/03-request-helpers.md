---
title: "Request helpers"
---
## Definition

The core fields (previous pages) are the raw facts. **Helpers** are the questions handlers ask every day, answered for you:

- "What is header X?" → `req.get("x-test")`
- "Which host did they ask for?" → `req.host` / `req.hostname`
- "Who really knocked, behind proxies?" → `req.ips`
- "Which door pattern matched?" → `req.route`
- "Is this an AJAX call?" → `req.xhr`
- "Can you speak JSON? HTML?" → `req.accepts(...)`
- "Give me byte range 2–5 of a 10-byte thing." → `req.range(10)`

Each helper is a plain read or a plain call on `req`. This page teaches them all, honestly — including the two (`fresh`, and forwarded-host handling) whose CP3 behavior has a caveat you must know.

## Header reads: `req.get(name)` and `req.header(name)`

```ts
const token = req.get("x-test");
const type = req.header("content-type");
```

Both spellings return the header value, or `""` when absent. Unlike the `req.headers` Map (lower-cased names only), these lookups are forgiving about the name's case. `""` is the missing test.

## Host reads: `req.host` and `req.hostname`

Alias twins: host name without the port.

```ts
// knock with header Host: example.com:8080
console.log(req.host);      // "example.com"
console.log(req.hostname);  // "example.com"
```

The port is stripped (including bracketed IPv6 forms: `[::1]:8080` yields `::1`). No Host header yields `""`. Honest caveat: the `X-Forwarded-Host` override lives behind trust-proxy machinery that CP3's generated calls do not engage for this helper — in a CP3 handler, `req.host`/`req.hostname` answer from the `Host` header. (The trust-proxy *chain* helpers below are the live ones.)

## `req.ips` — the proxy chain, client first

```ts
console.log(req.ips.length); // chain length
console.log(req.ips[0]);     // the client (first untrusted hop, when trust proxy is set)
```

- Without trust proxy: just `[req.ip]` — the direct peer.
- With trust proxy configured (`app.set("trust proxy", [...])` or the config flag): the resolved chain, **client first, socket peer last**. `req.ip` is then the first untrusted hop in that chain (the address your trust rules did not vouch for). The [settings page](../07-errors-settings-and-config/03-settings-trust-proxy-and-views.md) teaches the trust rules in full; the test-proven shape is a CIDR list with an `X-Forwarded-For` header.

## `req.url`, `req.route`, `req.app`

```ts
console.log(req.url);    // baseUrl + path + "?" + raw query string
console.log(req.route);  // matched pattern text, e.g. "/users/:id" ("" before a match)
console.log(req.app.path()); // mount prefix of the running sub-app ("/" at top level)
```

- `req.url` reassembles the address the way the visitor sent it: mount prefix, current (possibly stripped) path, and the raw query. It is the value to log and to redirect *to* safely.
- `req.route` — timing reminder from page 1: empty until a route matches.
- `req.app` — the handling server value; see [page 1's desk-facts corner](./01-the-request-object.md).

## `req.secure` and `req.protocol`

```ts
console.log(req.protocol); // "http" / "https"
console.log(req.secure);   // true exactly when protocol resolves to "https"
```

`secure` is derived: protocol === `"https"`. With trust proxy, a trusted X-Forwarded-Proto decides (first token, lower-cased); otherwise the connection's own scheme does.

## `req.subdomains` — labels left of the domain

```ts
// Host: a.b.example.com
console.log(req.subdomains); // ["a", "b"]
```

Drops the last two labels by default (the registered domain plus its top level) and returns the rest, left to right. The offset is fixed at 2 in CP3 handlers (there is no per-call option); hosts with two or fewer labels yield an empty list. IP-literal hosts have no subdomains.

## `req.xhr` — AJAX detector

```ts
if (req.xhr) { /* an XMLHttpRequest / fetch-style call from a page */ }
```

True exactly when the `X-Requested-With` header equals `XMLHttpRequest` (case-insensitive). Useful for "answer JSON to scripts, HTML to browsers" branching — combined with `req.accepts(...)` below.

## Content talk: `req.is(...)`, `req.accepts(...)`, `req.acceptsEncodings(...)`, `req.acceptsCharsets(...)`

**Negotiation** is the standard technical term for: "the visitor said what languages it understands; which of mine fits best?" Helpers answer it:

```ts
console.log(req.is("json"));                 // "json" when Content-Type is JSON, else ""
console.log(req.accepts("json", "html"));    // best type for the Accept header, else ""
console.log(req.acceptsEncodings("gzip"));   // best encoding for Accept-Encoding, else ""
console.log(req.acceptsCharsets("utf-8"));   // best charset for Accept-Charset, else ""
```

Rules in plain words:

- `is(...)` checks the **request's own Content-Type** (what the body *is*). It returns the first offered type that matches, or `""` (the web-framework `false`, spelled as empty here). No Content-Type means no match.
- `accepts(...)` checks the **Accept header** (what answers the visitor *can take*). Quality values (`;q=0.8` — "I prefer this at 80%") are honored: higher quality wins, then specificity (exact beats `type/*` beats `*/*`), then your offered order. No Accept header means "anything goes": the first offered type wins.
- Bare extensions expand both ways: `"json"` matches `application/json` (and `+json` suffix types for `is`), `"html"` matches `text/html`, and so on through the common web types.
- `q=0` means "explicitly refused" and is skipped — the standard way to express "never this one."
- The empty string `""` is the universal "no match" answer. Test with `=== ""`, not truthiness tricks.

## `req.range(size)` — byte ranges for partial answers

```ts
const ranges = req.range(10); // resource is 10 bytes
if (ranges.length > 0) {
  console.log(ranges[0].start + "-" + ranges[0].end);
}
```

Parses the `Range: bytes=...` header against a resource of `size` bytes. Supported forms: `a-b`, `a-` (to the end), `-n` (last n bytes), and comma-separated multiples. Ends clamp to `size - 1`. Results are `{start, end}` number pairs. Missing header, a non-`bytes` unit, or any invalid entry yields an empty list — partial-content serving is opt-in, never accidental.

## `req.fresh` and `req.stale`: current limitations

In web-framework land, `req.fresh` answers: "the client's cached copy is still fresh, compare its conditional headers against my response ETag/Last-Modified." The CP3 helper implements that comparison faithfully — GET/HEAD only, `If-None-Match` (with `*` and weak comparison) winning over `If-Modified-Since`.

**The caveat you must know:** in a CP3 handler, the response ETag/Last-Modified side of the comparison is empty (generated calls carry no response state into the helper), so the comparison has nothing to compare against and `req.fresh` answers `false` (and `req.stale`, its negation, answers `true`) — regardless of headers. Do not build cache-shortcut logic on `req.fresh` in CP3 today; if you need conditional handling, compare `req.headers.get("if-none-match")` against your own ETag value yourself (a few lines, fully in your control). This limitation is stated here rather than discovered by you in production.

## `baseUrl` / `originalUrl` under mounts

Helpers read mount state that the dispatcher maintains: inside a mounted Router, `req.baseUrl` is the accumulated prefix and `req.path` the remainder, so `req.url` rebuilds the full target. `req.originalUrl` preserves the as-received address (query-split in the plain top-level case, full capture under WebSocket upgrades). Log `req.originalUrl` for forensics, branch on `req.route` + `req.params` for logic.

## How accepts() ranks (specificity ladder)

When two Accept entries tie on quality, the more specific range wins (`application/json` over `application/*` over `*/*`), then earliest in the header, then your offered order. Suffix ranges (`application/*+json`) match offered types ending in `+json` under the same family. These ladders mirror the `accepts`/`negotiate` package behavior the helpers are modeled on — deterministic, and testable with a curl `Accept:` header in seconds.

## Common pitfalls

1. **Testing helper results for truthiness instead of `=== ""`.** Empty string is falsy too — but write the explicit test so the intent survives refactoring.
2. **Expecting `req.fresh` to short-circuit caches.** It cannot today (see caveat). Roll your own ETag compare.
3. **Reading `req.host` expecting the forwarded host behind a proxy.** CP3 answers it from `Host`; use the `ips`/trust-proxy machinery for client identity instead.
4. **Feeding `req.range` an unchecked size.** `size <= 0` yields no ranges by design; pass your real length.
5. **Asking `req.is("application/json")` with parameters attached.** Parameters (`; charset=...`) are stripped by the helper before matching — fine — but the *offered* strings should be bare types or extensions.

## Next step

The [response section](../03-response/index.md) — your voice for answering.
