---
title: "Create-server configuration"
---
## Definition

`createServer()` with no argument constructs the plain application. `createServer({...})` constructs the same application with construction-time configuration: thread count, TLS, CORS, static files, a body-size gate, proxy trust, a views directory, and the error handler — installed once, before the first route is registered.

Configuration helpers are installed at construction in a fixed internal order; helpers registered afterwards with `app.use` follow them in the dispatch sequence.

```ts
const app = createServer({
  threads: 2,
  cors: { origin: "https://app.example.com", credentials: true, maxAge: 600 },
  static: "public",
  bodyLimit: 1 << 20,
  trustProxy: true,
  views: "views",
  onError: (err, req, res) => { res.status(500).json({ error: "internal" }); },
});
```

The options must be an object literal (literal keys) — computed keys are a compile error at the call site, by design: construction wiring is startup code the compiler can check.

## Every key, one by one

### `threads` — how many event loops carry the app

---

> **⚠️ `threads: N` means N Workers — data is not shared**
>
> - **`threads: 20` is not a new feature/concept. It is just a shortcut for running 20 Workers internally.**
> - Each of the 20 loops is a Worker: its own event loop, its own HTTP server instance, and its own copy of module state (module initializers replay per loop).
> - **Data is NOT shared between them.** Globals, arrays, counters, and caches declared outside controllers exist once per loop — a counter increments per loop (20 loops means 20 separate counters), and a cache filled on one loop is invisible to the others. Connections/sockets are pinned to their loop and never migrate.
> - Only things designed to be shared stay shared: native pools/handles (e.g. the PostgreSQL pool behind a handle) are process-global by design — cp3-level variables are not.
> - Think Node cluster / 20 workers, not 20 goroutines sharing memory: Go-style sharing does not happen. If you need shared mutable state, use the explicit concurrent collections/atomics or a native pool; if you need one shared counter, use `threads: 1`.

---

- **What it is:** an integer ≥ 1. `1` (or omitted) is the classic single-loop server. Larger values run that many loops, one per OS thread, each with its own HTTP server instance and its own module-state copies — handlers may then run concurrently on different loops.
- **Validation:** literal `0`, negatives, fractions, NaN, and non-numbers are compile errors (`'threads' must be an integer >= 1`); a computed runtime value is judged by the constructor. In a `native`-mode package the value is the exact width `u8` (1–255 by construction of the type); in `typescript` mode it is a `f64`. The examples convert CPU counts explicitly (`parseTo<u8>(os.cpus() - 1)`) for exactly this reason.
- **Guidance:** start at 1. Go multi-loop only with a measured CPU-bound handler profile — and remember shared mutable state is then per-loop (module state is replayed per thread): counters, caches, and connections you keep in globals become per-thread islands. (Contrast the TCP server's `threads`, which means something entirely different — reuseport listeners on one loop. The [transport TCP options page](../../03-transport/01-tcp/03-socket-options.md) draws the contrast.)
- `threads` composes with every other key on this page (the config lowering carries it into the same construction).

### `tls` — serve the site over encrypted doors (https)

Three spellings, one fail-closed rule:

```ts
createServer({ tls: true });                                   // enabled, needs cert/key material below
createServer({ tls: { cert: "cert.pem", key: "key.pem" } });   // inline options object
const creds = tls({ cert: "cert.pem", key: "key.pem", minProtocol: "TLSv1.3" });
createServer({ tls: creds });                                  // factory value (reusable)
```

- **The factory:** `tls({...})` (named import) takes one object literal with string keys `cert`, `key`, `ca`, `passphrase`, `minProtocol`. Unknown keys and non-string values are compile errors naming the supported set. `minProtocol` accepts `"TLSv1.2"` (default), `"TLSv1.3"` (and the short `"1.2"`/`"1.3"` spellings); anything lower is refused.
- **`cert` / `key` are PEM file paths** (never inline PEM text on this path — the HTTP server's TLS stack takes files only; inline material belongs to the raw TLS sockets in the transport section). Files are read and checked for PEM markers **at construction**: missing/unreadable/non-PEM files throw `[ERR_TLS_INVALID_OPTIONS] ...` synchronously, before any socket exists. `tls: true` with no material fails the same way — **never** a silent downgrade to plaintext.
- **`passphrase`** decrypts an encrypted private key file. Omit for unencrypted keys.
- **`ca` — refused here, honestly:** setting `ca` in `createServer({ tls })` throws `[ERR_TLS_INVALID_OPTIONS] tls.ca (client-cert mTLS) is not supported in v0.2`. Client-certificate mutual TLS is not wired for HTTP servers today; do not configure it expecting enforcement. (The raw TLS *sockets* accept `ca` for verifying peers — different surface, different rules; transport section.)
- `tls: false` (or omitting the key) leaves the server plain http. The full TLS trust story (embedded Mozilla bundle, `SSL_CERT_FILE` override, TLS 1.2 floor) lives in the [TLS section](../../03-transport/03-tls/index.md).

### `cors` — permission notes from birth

An object with the five CORS keys (`origin`, `methods`, `headers`, `credentials`, `maxAge`) — each fully taught on the [CORS page](../04-middleware/02-cors.md). Installed as middleware at construction (second in the config order). Values: strings for origin/methods/headers, boolean for credentials, number (seconds) for maxAge. No array spellings: the lowering assigns the expressions directly, so write the comma-filled strings.

### `static` — a directory of files

- `static: "public"` (directory path string), or `static: { dir: "public" }` (object form; the lowering reads `dir`).
- Installed third (after limit and CORS) as the static-files helper — GET/HEAD serving, traversal-fenced, fallthrough on misses ([static page](../04-middleware/03-static-files.md) for behavior and limits).
- Ordering consequence: because construction helpers precede your `app.use` calls, a later `app.use(compression())` cannot pack config-served files. For packed files, use the middleware form for static *after* your compression middleware (compression page, recipe B).

### `bodyLimit` — the size gate, first in line

A byte count (number). Installed **first** during construction: over-limit bodies are refused 413 (`payload too large`) before CORS, static, parsers, or handlers see them ([body-limit page](../04-middleware/04-body-limit.md) for edge values — numbers only here, no size strings).

### `trustProxy` — believe the forwarded protocol (boolean here)

- **`true`:** `req.protocol` reads the left-most `X-Forwarded-Proto` hop instead of always reporting the connection scheme. effects are scoped to `req.protocol` in this simple form.
- Richer trust rules (CIDRs, named ranges, hop counts — plus `req.ip`/`req.ips` resolution) live in the *settings* surface: `app.set("trust proxy", ...)`. Page 3 teaches both and when each applies. Note the config spelling is boolean-only: a string here is a compile error ("must be a boolean") — use settings for the rich forms.

### `views` — the template directory for `res.render`

- `views: "views"` (path string) or `views: { dir: "views" }`.
- Points the renderer's file lookup at that directory. Rendering itself (engines, locals, `app.render`) is page 3's material; this key only installs the directory (equivalent to `app.set("views", dir)` at construction).

### `onError` — the error catcher, pre-registered

A handler `(err, req, res) => ...` (3-arg; a 4-arg form is accepted the same way as `app.onError`). Installed into the single error slot at construction — see page 1 for the full semantics. It composes with later `app.onError`/`app.use` error registrations by replacement (one slot).

## The reserved keys (accepted, validated, deliberately inert)

These keys type-check at the call site and are then **ignored** by the current lowering — accepted for forward compatibility, enforced nowhere:

- `maxConnections`, `idleTimeout`, `maxWriteBuffer` (numbers)
- `timeout` (number)
- `json`, `urlencoded` (objects — note: these do **not** install body parsers; use `app.use(json())` & friends)
- `timeouts` (object)

Honesty rule: if you write `createServer({ timeout: 30 })` expecting a request timeout, nothing times out. This page names the inert set so the silence never surprises you. (The *TCP* server's same-named options are real — different surface, transport section.)

## Installation order (config furniture, bolted in this order)

1. TLS validation (files checked; failure throws before any server exists).
2. Server built (with `threads` loops if asked; TLS enabled on it).
3. `bodyLimit` middleware (if set) → `cors` middleware (if set) → `static` middleware (if set).
4. `trustProxy` flag applied; `views` directory registered; `onError` installed into the slot.

Your own `app.use(...)` helpers append *after* all of this — the ordering recipes on the [middleware index](../04-middleware/index.md) assume exactly this starting position.

## `createServer()` vs TLS-failure shapes

Two failure families, both synchronous throws at construction (startup code, ordinary `try`/`catch` territory):

- **`[ERR_TLS_INVALID_OPTIONS] ...`** — missing cert/key, unreadable/non-PEM files, refused `ca`, bad `minProtocol` (the latter is usually caught at compile time by the `tls({...})` literal check first).
- **Thread-count errors** — compile-time for literals (CP3401-style diagnostics), constructor throws for computed values.

A failed construction leaves **no half-built server** and certainly no plaintext listener: fail-closed means fail-absent.

## Loops, module state, and `threads` composition

With `threads > 1`, each loop replays module-scope initializers onto its own thread-local state before its server instance exists. Consequences: globals are per-loop (a counter increments per-loop, not globally); connections and sockets pinned to one loop never migrate; and `app.on(...)`/route registrations must happen... they are replayed by the same mechanism that replays your module code, so ordinary top-level registration code "just works" per loop. This is why the multi-loop mode is opt-in: single-loop is the mental model everything else in this chapter assumes.

## Common pitfalls

1. **Inline PEM in `createServer({ tls })`.** Files only; inline belongs to raw TLS sockets.
2. **Setting `tls.ca` expecting mTLS.** Refused at construction in v0.2. (Raw sockets differ.)
3. **Expecting reserved keys to enforce.** `timeout`, `json`, `timeouts` & friends are inert here.
4. **String `trustProxy` in config.** Boolean only; rich forms live in settings (page 3).
5. **Forgetting construction order vs compression.** Config static precedes your compression middleware.
6. **Reach for `threads` before measuring.** Per-loop state islands surprise; start at 1.

## Next step

[Settings, trust proxy, and views](./03-settings-trust-proxy-and-views.md) — the runtime dials after construction.
