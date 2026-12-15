---
title: "Server"
---
## Definition

A **server** is a program that listens for incoming requests and produces responses.

1. Construction creates the application object: `createServer()`.
2. Route registration associates request patterns with handlers: for example, "requests with method GET and path `/health` produce this response." Each such association is a **route**.
3. `listen(port)` begins accepting requests on a port.
4. An incoming request invokes the matching handler with two arguments:
   - `req` — the request data: method, path, headers, parameters, and body.
   - `res` — the response mechanism: set a status, set headers, and send the body.
5. The first response sent completes the request. If no route produces a response, the server itself answers 404 ("not found").

In summary: **routes select handlers, handlers produce responses, and `listen` starts accepting requests.** The remaining material in this section — middleware, cookies, body parsing, compression — extends each of these three mechanisms.

## Your first server, completely

```ts
import console from "std/console";
import { createServer } from "std/network";

const app = createServer();

app.get("/health", (req, res) => {
  res.text("ok");
});

app.listen(48237, () => {
  console.log("listening on http://localhost:48237");
});
```

Step by step:

1. `createServer()` constructs the application. No listener exists yet; no request can arrive.
2. `app.get("/health", handler)` registers a route: GET requests whose path is exactly `/health` invoke this handler. The handler receives `(req, res)` and, in this example, answers with `res.text("ok")` — status 200, body `ok`.
3. `app.listen(48237, callback)` binds port 48237. The callback runs once the listener is bound, which is why "listening" output belongs there and not before it.
4. The program then remains active. It does not exit while the listener is active; that behavior is correct, not a hang. `app.close()` stops the listener when serving is complete (test programs and graceful shutdowns require it).

Try it:

```text
curl http://localhost:48237/health
```

The expected output is `ok`. A request with no matching route receives the server's automatic answer:

```text
curl http://localhost:48237/nope
```

Body: `not found`, status 404. That 404 is automatic — covered properly in [routing](./01-routing/index.md).

## HTTP methods

A route is for one kind of request, named by an HTTP **method** (verb):

- `app.get(path, handler)` — read/look requests.
- `app.post(path, handler)` — requests carrying a body to create/send.
- `app.put(path, handler)` — requests carrying a full replacement.
- `app.delete(path, handler)` — removal requests. (CP3 spells it `delete` in your source; the compiler takes care of the rest.)
- `app.patch(path, handler)` — partial-amendment requests.
- `app.head(path, handler)` — "headers only, please" requests (the body is not sent).
- `app.options(path, handler)` — "what do you allow?" requests (CORS preflights use these; see the [CORS page](./04-middleware/02-cors.md)).
- `app.any(path, handler)` and its twin `app.all(path, handler)` — routes for *every* kind of request.

A path may also be an **array of paths** (`app.get(["/a", "/b"], handler)` registers once per element), and a handler slot may be an **array of handlers** that run in order, each able to pass the request along with `next()`. Both forms are taught in [routing](./01-routing/index.md).

## Handlers: sync, async, and the return annotation you may see

A handler is an arrow function `(req, res) => { ... }`. Two spellings matter:

- **Plain (synchronous):** answers immediately. `res.text("ok")`.
- **Async:** `async (req, res) => { ... }` — needed when the handler itself awaits something (`await req.text()`, `await req.json<T>()`). The server waits for the handler's promise before deciding the request is finished. You may also see old tests annotate the return as `: undefined` or `: Promise<undefined>` — both are accepted; the unannotated form is the modern habit.

```ts
app.post("/echo", async (req, res) => {
  const body = await req.text();
  res.text("you sent: " + body);
});
```

## Listen forms and port assignment

- `app.listen(port)` — start listening on all interfaces.
- `app.listen(port, callback)` — callback once bound.
- `app.listen(port, host, callback?)` — bind one address (for example `"127.0.0.1"` when only this machine should connect).
- `app.listen(port, host, backlog, callback?)` — the backlog number is accepted for compatibility; the underlying server has no backlog parameter, so it changes nothing. Tuning it has no effect and should not be attempted.
- **`app.listen(0, ...)`** requests a free port from the operating system. After listening, `app.addressPort()` reports the assigned port — the standard mechanism for tests and for tools that print a URL:

```ts
app.listen(0, "127.0.0.1", () => {
  console.log("listening on port " + app.addressPort());
});
```

Events: `app.on("listening", callback)` fires on a successful bind; `app.on("error", (message) => ...)` receives a bind failure as text *instead of* a throw (without that handler, a failed bind throws, as usual). `app.close()` is a graceful shutdown: it stops accepting new connections, allows in-flight requests to finish, and then closes the remaining connections. A second call while draining forces immediate closure.

## Contents of this section

Read in order:

1. [Routing](./01-routing/index.md) — routes, patterns, parameters, regex paths, the Router, sub-apps
2. [Request](./02-request/index.md) — what `req` knows: method, path, params, query, headers, helpers
3. [Response](./03-response/index.md) — what `res` can say: status, send forms, streaming, files, templates
4. [Middleware](./04-middleware/index.md) — helpers that run before handlers: compression, CORS, static files, body limits, and custom middleware
5. [Cookies](./05-cookies/index.md) — named values stored by the browser and returned on later requests
6. [Body parsing](./06-body-parsing/index.md) — conversion of the incoming body to a parsed value
7. [Errors, settings, and config](./07-errors-settings-and-config/index.md) — the 500 path, `onError`, `createServer({...})`, trust proxy, views
8. [WebSockets on the server](./08-websockets-on-the-server.md) — upgrading a request to a persistent bidirectional connection

## Execution model: one loop, many requests

All requests are handled on the program's event loop (one thread per loop; see the `threads` option in [configuration](./07-errors-settings-and-config/02-create-server-configuration.md) for the multi-loop form). `threads: N` means N Workers internally, and data is not shared between them — see the callout under `threads` in [configuration](./07-errors-settings-and-config/02-create-server-configuration.md). Handlers never run concurrently on one loop, which is why shared counters in example programs require no locks; the CP3 `examples/servers/echo-api` program relies on exactly this property. Async handlers pause only their own request without stopping the loop: while one request body is being read (`await req.text()`), other requests proceed.

The request body **streams in while your handler runs**: dispatch happens at headers time, chunks accumulate behind `req`, `req.body` streams them to subscribers, and the buffered readers (`req.text()` / `req.json<T>()` / `req.formData()`) resolve on completion. Body limits refuse mid-upload, the moment the accumulated size crosses the ceiling (see [body limits](./04-middleware/04-body-limit.md) and [reading the body](./02-request/02-reading-the-body.md)).

## Registration order determines matching

Routes are consulted **in registration order**, and the first handler that sends a response ends the request. A catch-all route registered first shadows every route registered after it; a middleware that answers early (CORS preflight, a body-limit refusal) prevents later routes from receiving that request. This single rule accounts for nearly every case of a route not running. The [middleware index](./04-middleware/index.md) develops the complete model.

## Common pitfalls

1. **Pinning `listen` before routes and expecting late routes to be missed** — they are not missed (routes can be added any time before... in fact, adding routes after `listen` works too, because routes are consulted per request). The real ordering trap is *among routes*, not versus `listen`.
2. **Forgetting `close()` in a test program** — the process remains active indefinitely while listening.
3. **Answering twice.** The first terminal write wins; later sends in the same handler do not start a new response. (Response page shows which calls are terminal.)
4. **Assuming a silent handler stalls.** In CP3's dispatcher, a handler that neither answers nor calls `next()` lets the chain move on to the next route; if nothing ever answers, the request gets the automatic 404. (Middleware page has the full semantics.)
5. **Binding a fixed port in tests or tools without `0`.** Port collisions present as startup failures. `listen(0)` together with `addressPort()` requests a free port from the operating system.

## Express completion

A `createServer()` app carries the full settings surface: `app.engine(ext, fn)`, `app.locals`, `app.settings`, `app.render(view, options?)`, one-argument `app.get(name)`, `app.set(name, value)`, and `app.enable`/`disable`/`enabled`; `res.render`, `res.locals`, and `req.protocol` resolve through the same per-request scope (see [settings](./07-errors-settings-and-config/03-settings-trust-proxy-and-views.md)). Setting values are scalars (string, number, boolean, null, string array); function-valued settings are not supported. `"trust proxy"` accepts a boolean, a hop count, the named ranges (`loopback`, `linklocal`, `uniquelocal`, `trust all`), a single CIDR string (`"10.0.0.0/8"`), or a CIDR list (`["10.0.0.0/8", "192.168.0.0/16"]`): the forwarded chain is walked from the socket and the client is the first untrusted hop.

`res.send(payload?)` dispatches on the payload: a string answers `text/html`, a `Buffer` answers `application/octet-stream`, an object/array (or other value) answers JSON, another scalar answers JSON, and a number keeps the pinned cp3 meaning — that status with an empty body (this deviates from Express, whose `res.send(200)` bodies `"OK"`; cp3 fixtures pin the empty form). `res.sendStatus(code)` sends the status with its reason phrase as the body. `res.jsonp(payload, status?)` answers `callback(<json>);` as `text/javascript` when the query carries `callback`, else plain JSON. `res.statusMessage` is a writable string: when set, it replaces the default reason phrase on the status line.

Request helpers: `req.get(name)` / `req.header(name)` (the header value or `""`), `req.host` (alias of `hostname`), `req.ips` (the trust-proxy-resolved chain, client first; without trust proxy just `[req.ip]`), `req.url` (`baseUrl + path + query string`), `req.route` (the matched pattern, e.g. `"/users/:id"`), `req.app` (the handling server; without a bound server a fresh default one), and `req.range(size)` (parsed `Range` header entries with numeric `start`/`end`, clamped to `size`; missing/invalid yields `[]`).

Listening and discovery: `app.listen(port, host?, callback?)` and `app.listen(port, host, backlog, callback?)` (backlog is accepted for compatibility; the vendored uWS listen API has no backlog parameter). `app.addressPort()` returns the bound port. `app.on("listening", cb)` fires on a successful bind; `app.on("error", cb)` receives the failure text instead of a throw (without it, a failed bind still throws).

Shutdown: `app.close(callback?)` is graceful — it closes the listen socket first (no new connections), lets in-flight requests finish, then closes the rest and runs the callback once (asynchronously, after the drained responses have reached their clients). `app.close()` with no callback drains silently and releases the loop; a second `close()` while draining force-closes every socket immediately. `app.closeIdleConnections()` closes tracked keep-alive sockets with no in-flight request (best effort). Scaled (`threads > 1`) servers stop their loops together via the scaled shutdown rather than draining per socket.

Paths, handlers, and sub-apps: verb first arguments accept `string | string[]` (array paths register once per element), and handler arrays (`app.get(path, [h1, h2])`) run in order. Sub-apps mount with `app.use(prefix, subApp)` / `app.use(subApp)`: the sub-app's routes registered **at mount time** are copied into the parent with the prefix prepended (a deviation from Express live mounting), and `subApp.mountpath` / `subApp.path()` report the prefix (inside a handler, `req.app.path()` does).

Route patterns additionally support `:name?` optional parameters (may be absent), `*name` named wildcards (`req.params` gains the named entry), and `:name(regex)` constrained segments (the segment must fully match, e.g. `:id(\d+)`) on both the server dispatcher and `Router`.

## Next step

[Routing](./01-routing/index.md) — routes in detail: patterns, parameters, and the first matching rule.
