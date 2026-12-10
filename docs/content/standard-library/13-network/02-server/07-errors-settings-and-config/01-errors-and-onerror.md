---
title: "Errors and onError"
---
## Definition

Something in a handler went wrong: a throw, a rejected promise, `req.json<T>()` meeting a malformed body. The request still deserves an answer, and exactly one of two voices gives it:

1. **Your catcher** (`onError`), if you registered one and nothing was sent yet. It receives the failure plus the live `req`/`res` and answers however you like.
2. **The default 500** (`internal server error`, one request only). The server survives and serves the next request normally.

That is the entire error model. There is no chain of error middlewares, no `next(err)` propagation — CP3 signaling is *throwing*, and catching is *one slot*.

## The path, step by step

For every request, independently:

1. Middleware, param callbacks, and handlers run in line order (async ones awaited).
2. A synchronous throw anywhere, or an async rejection, stops the walk immediately.
3. If a response was **already sent** for this request, the story is over — the sent answer stands; nothing can rewrite it.
4. Else, if an error handler is registered, it runs with `(err, req, res)`:
   - It may answer (any status/body — test suites pin a 599 `onerror-caught` answer).
   - If it *itself* throws or rejects, the fallback is the default 500 (when still unsent).
5. Else (no catcher): **500 `internal server error`**.

Later requests are unaffected in every branch. One bad body never takes the server down.

## Registering the catcher (three spellings, one slot)

```ts
// A. the named method (3 parameters):
app.onError((err, req, res) => {
  res.status(500).json({ error: "internal" });
});

// B. a 4-parameter app.use arrow — classified as an error helper:
app.use((err, req, res, next) => {
  res.status(500).json({ error: "internal" });
});

// C. at construction (same slot, installed by config):
const app2 = createServer({
  onError: (err, req, res) => { res.status(500).text("internal"); },
});
```

The fine print (all load-bearing):

- **One slot, last registration wins.** Registering B after A replaces A. There is no error-helper chain.
- **4-arg helpers never run on the happy path.** Classification is by arrow arity at registration.
- **The 4th parameter (`next`) is a no-op continuation** in CP3's lowering — the normal walk does not resume through it. Answering is the catcher's job.
- **Sync or async catchers both work** (the dispatcher awaits a promise-returning catcher; a rejection degrades to the default 500 as in step 4).
- **Registration position does not scope the catcher.** Unlike route-ordered middleware, the single catcher sees failures from the whole line, wherever it was registered. Register it once, early, and forget position.

## What `err` is, and the `httpError` value

Handlers usually throw `new Error("message")`; the catcher receives that thrown value (`err` is the runtime's thrown-value binding — for Error values, `err.message` reads the text). Log specifics there; answer generics on the wire.

CP3 also offers a typed error value factory:

```ts
import { httpError } from "std/network";

throw httpError(404, "user not found");
```

`httpError(status, message)` builds a value with readable fields: `status` and its twin `statusCode`, `expose` (true exactly when status is under 500 — "safe to show the client"), `message`, `code`, and `stack` (strings, empty when unset).

**The honesty box:** throwing an `httpError` value does **not** by itself set the response status — the stock dispatcher knows only "throw → catcher-or-500." The value earns its keep *inside your catcher*, which can branch on it:

```ts
app.onError((err, req, res) => {
  // err is the thrown value; when it is an httpError value, its
  // status/message/expose fields describe the intended answer.
  res.status(500).json({ error: "internal" });
});
```

Read the fields defensively (not every thrown value is an `httpError`), and decide exposure yourself: `expose` true → the message is client-safe by construction; false → answer generically and log the detail.

> tree note: the runtime sources also contain a richer error-chain implementation (ordered error helpers, an HTML default handler, status-text rendering) at the C++ level. It has no CP3 source spelling reachable today beyond `httpError(...)` values and the single catcher slot above. If you meet those names in runtime sources, they are machinery ahead of their CP3 surface.

## Which failures take this path (and which do not)

- **Take the error path:** handler/middleware/param throws and async rejections (including `await req.json<T>()` and `await req.text()` failures in handlers), thrown `httpError` values, synchronous configuration throws at call sites inside handlers (e.g. signed-cookie-without-secret).
- **Answer themselves, never reaching the catcher:**
  - Body-parsers' 400/413 refusals (body-parsing section).
  - The `bodyLimit` gate's 413 (middleware section).
  - CORS preflight answers (204) and static-file serves/misses.
  - The automatic 404 when the walk ends silently.
- **Config-time failures** (bad TLS material, bad compression options, bad `threads`) throw at construction in your startup code — catchable there with ordinary `try`/`catch`, in scope no server exists yet to catch them.

## Common pitfalls

1. **Registering two catchers expecting a chain.** One slot; second replaces first.
2. **Letting parser 400s surprise you in the catcher.** They never arrive there (direct answers).
3. **Throwing after sending, expecting a rewrite.** Sent is sent.
4. **Leaking exception text to clients.** Answer generic; log specific. Use `expose` discipline.
5. **Expecting `throw httpError(404, ...)` to auto-answer 404.** Your catcher must read it and answer.
6. **Trying `next(err)` to signal.** Compile error. Throw.

## Next step

[Create-server configuration](./02-create-server-configuration.md) — the whole `createServer({...})` surface, key by key.
