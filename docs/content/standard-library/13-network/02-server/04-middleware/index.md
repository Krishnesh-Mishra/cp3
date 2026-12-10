---
title: "Middleware"
---
## Definition

**Middleware** is a line of helpers standing between the door and your handlers. Every request walks the line first:

```text
knock ──> helper 1 ──> helper 2 ──> your handler ──> answer
            │              │
            └─ may answer here (knock's story ends)
```

Each helper ("middleware") receives the same `req` and `res` as a handler, plus one extra gift:

- **`next`** — the "pass it on" button. Calling `next()` (or `await next()` in an async helper) hands the request to the next helper or route in line.

A helper has three honest choices per request:

1. **Pass it on** — call `next()`, possibly after stamping headers or notes. (`await next()` lets you also do work *after* the rest of the line finishes — the classic before/after wrapper.)
2. **Answer it** — send a response (`res.text(...)`, a refusal, a redirect). The request's story ends; nothing later in the line runs for this request.
3. **Stay silent** — do neither. In CP3's dispatcher the walk then moves on anyway (see the semantics box below). Silence is not how you stop a request in CP3; *answering* is.

In other words: middleware is the assembly line before your answer — compression packs the body, CORS answers permission requests, static serving hands over files, body limits refuse oversize bodies, and your own helpers log, guard, and annotate.

## Dispatch sequence

Registered in this order, the routes and helpers form one ordered line. For each request, the server walks from the top:

1. Helper registered first runs first, whether it was pinned with `app.use(...)` or installed by `createServer({...})` config.
2. A helper that calls `next()` (or finishes silently) yields to the next entry.
3. A route route whose verb and pattern match runs its handler (with `app.param(...)` callbacks first, when applicable).
4. The first entry that **sends a response** ends the walk. `res.sent()` is the dispatcher's stop signal.
5. If the walk ends and nothing was sent, the server answers **404 `not found`** itself.
6. If anything **throws** (or an async helper/handler rejects) before an answer was sent, the error path runs: your `onError` handler if one is registered, else **500 `internal server error`** for that request only. The server keeps serving later requests.

## `next()` semantics in CP3

- **Spelling:** `next()` takes **no argument** in CP3 source. `next("route")`, `next(err)`, and friends are compile errors at an `app.use(...)` site (a test case pins this diagnostic). The continuation is documented as `() => Promise<undefined>`: call it, or `await` it.
- **`await next()`** in an async helper runs the rest of the line *inside* your helper's pause, then resumes you. Use it for symmetric before/after work (timing, cleanup, post-processing). Without `await`, `next()` still advances the walk synchronously; the `await` form is about *your* code continuing after.
- **Silent helpers advance anyway.** Unlike strict web-framework dispatchers (where forgetting `next()` stalls the request forever), CP3's dispatcher continues the walk after a settled handler that neither sent nor called `next()`. Practical consequence: to *stop* a request you must answer it; to *observe* a request you may stay silent safely.
- **Double `next()`** is harmless: the walk cursor has already moved past you; the second press does not re-run anything.
- **Error signalling is throwing**, not `next(err)`: `throw new Error(...)` synchronously, or let an async helper's rejection propagate. The dispatcher routes it to `onError` (single slot — see page 5) or the default 500, *provided nothing was sent yet*. A throw after sending cannot rewrite the answer already gone.
- **Handler arrays** (`app.get(path, [h1, h2])`): each handler's `next()` advances to the next array element; the last element's `next()` continues the outer walk. Answering in any element ends everything.

> The fuller C++ middleware engine in the tree (`MiddlewareEngine` with a `webserverNext` offering `next("route")`, `next.route()`, and `next(err)` semantics) used by the C++ runtime tests. It has **no CP3 source spelling** reachable from `app.use(...)` today — CP3 code uses the `next()`-only continuation above. Documented here so the names, if you meet them in runtime sources, do not confuse you.

## Mounted middleware: `app.use("/prefix", fn)`

```ts
app.use("/api", (req, res, next) => {
  console.log("api knock: " + req.path);
  next();
});
```

- The mount matches on a **segment boundary**: `/api` engages for `/api` and `/api/...`, never for `/apix`. Mounts `"/"` and `"*"` (and the no-mount form `app.use(fn)`) match everything.
- While the mounted helper runs, `req.path` is the part **below** the mount (`/` at the mount point), `req.baseUrl` carries the prefix, and `req.originalUrl` keeps the full address. When it calls `next()`, the originals are restored for whatever runs next.
- Mounted *factories* work the same way: `app.use("/assets", compression({...}))` packs only requests under `/assets` (the compression fixture pins exactly this form).

## The built-in helpers (this sub-section)

1. [Compression](./01-compression.md) — pack outgoing bodies smaller (the flagship page: every option, slowly)
2. [CORS](./02-cors.md) — answer browser permission requests and stamp permission notes
3. [Static files](./03-static-files.md) — serve files from a directory, safely fenced
4. [Body limit](./04-body-limit.md) — refuse oversize incoming bodies with 413
5. [Writing your own middleware](./05-writing-your-own-middleware.md) — the signature, mounts, error helpers, async patterns

Plus two factory helpers taught with cookies and parsing: `cookieParser(...)` in the [cookies section](../05-cookies/index.md) and the body parsers in [body parsing](../06-body-parsing/index.md).

## Ordering recipes that bite people

- **Compression before senders.** Install `compression()` before the routes/static that produce large bodies. A handler that answers before the compression helper ran leaves unpacked. (Install order = walk order.)
- **Limits before parsers before handlers.** `bodyLimit` (413) → parsers (400/413) → your handler. Config installs the limit first automatically.
- **CORS early.** Preflight requests are answered by the CORS helper alone; anything registered *before* it still sees every request. Put CORS first among your own helpers when browsers are the audience.
- **Config-installed helpers are already in line at position zero-ish**: `createServer({ bodyLimit, cors, static })` installs limit → cors → static at construction time. Helpers you add with `app.use` afterwards run *after* them — including a `compression()` you hoped would pack static files (it cannot; the static answer already left). The [static files page](./03-static-files.md) shows the working arrangement.

## Common pitfalls

1. **Calling `next("route")` or `next(err)` in CP3 source.** Compile error by design. Skip with answers/structure; signal errors by throwing.
2. **Staying silent to "block" a request.** Silence advances the walk. Answer to stop.
3. **Registering the catch-all first.** It answers everything below it. Last, always.
4. **Forgetting `await` where after-work matters.** Plain `next()` advances; `await next()` resumes you afterwards.
5. **Expecting config static + later compression to compose.** Order forbids it (see recipes).

## Next step

[Compression](./01-compression.md) — what compression is, which coding is selected when, and every option in detail.
