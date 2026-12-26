---
title: "Writing your own middleware"
---
## Definition

A middleware is a helper standing in the line (index page): it receives the request (`req`), the voice (`res`), and the pass-it-on button (`next`). You write one when several handlers need the same before-work — logging, guarding, stamping headers — or when work must wrap everything else (timing, cleanup).

```ts
app.use((req, res, next) => {
  console.log(req.method + " " + req.path);
  next();
});
```

That is already a complete middleware. The rest of this page is the honest fine print: signatures, mounts, async manners, and error helpers — including the two famous spellings CP3 deliberately does *not* accept.

## The signature

```ts
(req, res, next) => { ... }              // synchronous helper
async (req, res, next) => { ... }        // asynchronous helper (may await)
```

- `req` / `res` are the request/response objects from the request and response sections.
- `next` is a callable continuation: `next()` passes the request onward; `await next()` passes it onward *and resumes you afterwards* (before/after wrapping). It takes **no arguments** — see the errors subsection for how failures are signalled instead.
- Return value: handlers may be sync (`undefined`) or async (`Promise<undefined>`); the dispatcher treats both uniformly and waits for async ones. The `: undefined` annotation style appears in older tests; unannotated arrows are the modern habit and type just as well.

## Registration forms

```ts
app.use(fn);                 // every knock
app.use("/api", fn);         // knocks at or under /api (segment boundary)
app.get("/x", [fn, handler]); // helper composed into one sign's handler array
```

- **Global** (`app.use(fn)`): runs for every request that reaches its position in the line.
- **Mounted** (`app.use(mount, fn)`): engages only at/under the mount (segment boundary — `/api` never matches `/apix`; mounts `"/"` and `"*"` mean "everywhere"). While it runs, `req.path` is the remainder below the mount and `req.baseUrl` carries the prefix; both restore when it passes the request on. Mounted *factories* (`app.use("/assets", compression({...}))`) behave identically.
- **In a handler array:** each element's `next()` advances within the array; answering in any element ends the request; the last element's `next()` continues the outer walk.

Registration order is execution order, always. A helper registered after an answering route sees only the requests that route did not answer.

## The three choices, with real code

**Pass it on (possibly after stamping):**

```ts
app.use((req, res, next) => {
  res.header("x-powered-by", "cp3");
  next();
});
```

**Answer it (the request ends here):**

```ts
app.use((req, res, next) => {
  if (req.path === "/teapot") {
    res.status(418).text("teapot");
    return;                      // answered: nothing later runs for this knock
  }
  // fall through: silent helpers advance the walk in CP3's dispatcher
});
```

(Real fixture shape, minus the logging. Note the honest CP3 rule from the index page: silence advances; only answering stops the line.)

**Wrap around everything else (`await next()`):**

```ts
import console from "std/console";

app.use(async (req, res, next) => {
  console.log("before: " + req.method + " " + req.path);
  await next();                                   // the rest of the line runs here
  console.log("after:  " + req.method + " " + req.path);
});
```

`await next()` is the before/after pattern: observations after downstream handlers finish (including their answers) see the completed request. Plain `next()` without `await` still advances the walk; your code after it runs *before* downstream handlers resume... precisely: without `await`, statements after `next()` execute immediately in your helper's turn, while downstream work happens when the dispatcher continues. Choose by intent: stamp-and-pass = plain; measure-and-report = awaited.

## Async middleware

```ts
app.use(async (req, res, next) => {
  const body = await req.text();       // resolves when the streamed body completes (and claims it)
  if (body.length > 1000000) {
    res.status(413).text("payload too large");
    return;
  }
  next();
});
```

- Async helpers are awaited by the dispatcher before the walk decides anything (404 included). Awaiting `req.text()` / `req.json<T>()` inside a helper is safe and idiomatic — remembering the one-reader claim: a helper that buffers the body leaves downstream handlers to the stream or the canonical form, not a second buffered read.
- A rejection inside an async helper takes the error path (next subsection) — same as a synchronous throw.
- Storing `next` and calling it later (after an `await` of your own) is safe: the continuation outlives your turn. Calling it twice is harmless (the cursor already moved).

## Errors: throwing is the signal; `onError` is the catcher

CP3 middleware signals failure by **throwing** (sync) or **rejecting** (async). There is no `next(err)` spelling — `next(anything)` is a compile-time arity error. Two catcher spellings exist, and they share **one slot**:

```ts
// Spelling A: named catcher (3-arg)
app.onError((err, req, res) => {
  res.status(500).json({ error: "internal" });
});

// Spelling B: 4-arg middleware — an arrow with four parameters is
// classified as an ERROR helper and routed to the same slot:
app.use((err, req, res, next) => {
  res.status(599).text("caught");
});
```

Fine print, all load-bearing:

- **One slot.** The app has a single error handler. Registering a second (`onError` after `onError`, or a 4-arg `use` after either) **replaces** the first. There is no chain of error helpers in CP3's dispatcher.
- **4-arg helpers never run on the happy path.** Classification is by arrow arity at the `use` site: four parameters ⇒ error helper, stored in the slot, invoked only on failure.
- **The 4th `next` parameter is a no-op continuation** in CP3's lowering (the error chain has already ended). Answering is the helper's job; calling that `next()` does not resume the normal walk.
- **Config twin:** `createServer({ onError: (err, req, res) => {...} })` installs the same slot at construction.
- **Failure coverage:** a throw/rejection in middleware, a param callback, a handler, or an async continuation routes here **only if nothing was sent yet**. If the response already went out, the catcher's answer cannot unsend it; the dispatcher falls back to leaving the sent answer alone. A catcher that itself throws/rejects degrades to the default 500 (`internal server error`) when nothing was sent.
- **Default with no catcher:** 500 `internal server error` for that request; the server keeps serving.

What `err` is: the thrown value as bound by the runtime (an `Error` object's message is the usual read: `err.message` when the value is an Error). Catchers in the test suites answer fixed shapes (status 599 text `onerror-caught` in one fixture) without inspecting `err` — a perfectly good pattern when the detail belongs in logs, not wire bodies. Do not leak internal exception text to clients by habit; answer generic, log specific.

## A combined server, assembled

```ts
import console from "std/console";
import { createServer, compression, bodyLimit } from "std/network";

const app = createServer();

app.use(async (req, res, next) => {            // 1. wrapper (outermost)
  console.log("in:  " + req.method + " " + req.path);
  await next();
  console.log("out: " + req.method + " " + req.path);
});

app.use(bodyLimit(1 << 20));                    // 2. refuse oversize letters
app.use(compression({ threshold: "1kb" }));     // 3. pack outgoing answers

app.use("/admin", (req, res, next) => {         // 4. mounted guard
  if (req.get("x-admin") === "") {
    res.status(403).text("forbidden");
    return;
  }
  next();
});

app.onError((err, req, res) => {                // 5. the one error slot
  console.log("error: " + err);
  res.status(500).json({ error: "internal" });
});

app.get("/health", (req, res) => { res.text("ok"); });
app.post("/admin/echo", async (req, res) => {
  res.text(await req.text());
});

app.listen(48237, () => console.log("listening"));
```

Read the line top-to-bottom as a request experiences it: timing opens, size gate, compression middleware armed, admin guard (only under `/admin`), route, and — on any throw — the single catcher. That ordering discipline (gate early, pack before senders, guard by mount, one catcher) is most of production middleware craft in miniature.

## `next()` in handler arrays vs app middleware

In a handler array (`[h1, h2, h3]` on one route), `next()` means "next *element*"; answering means done; silence in h1... the composed list advances only via `next()` — a silent middle element ends the list *without* calling the outer continuation, so the request then takes the dispatcher's next route (or 404). Contrast app-level middleware, where silence advances anyway. Practical rule: inside arrays, always either answer or call `next()` — never drift.

## The C++ engine's richer next

The runtime tree's `MiddlewareEngine` (C++ level) supports `next("route")` (skip the rest of a route stack), `next.route()`, and `next(err)` entering/leaving error layers, with mount matching and 404/500 terminals of its own. None of it has a CP3 source spelling today (the engine is reached from generated C++ only); CP3 code gets `next()` + throwing + the single error slot. If a future CP3 surface grows route-skip/error-continuation spellings, this page is where they will be documented — until then, structure with answers, mounts, and throws.

## Common pitfalls

1. **`next(err)` / `next("route")` in CP3 source.** Arity error by design. Throw instead.
2. **Two error catchers, expecting a chain.** One slot; the second replaces the first.
3. **Silence as a stop mechanism.** Silence advances (app level). Answer to stop.
4. **Forgetting `await` in a wrapper.** After-work then runs before downstream, not after.
5. **Guard mounted at `/` when you meant an area.** "/"."*"." mounts match everything; name the prefix.
6. **Helpers registered after answering routes, expecting them to run.** Order is order.

## Next step

[Compression](./01-compression.md) if you landed here first (the compression middleware in depth), [CORS](./02-cors.md) for the permission helper, or onward to [cookies](../05-cookies/index.md) — small named notes browsers bring back to you.
