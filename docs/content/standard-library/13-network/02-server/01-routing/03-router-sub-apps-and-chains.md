---
title: "Router, sub-apps, and chains"
---
## Definition

As an app grows, one long list of routes gets unwieldy to scan. Two organizing tools help:

1. **A Router** is a *bundle of routes* you carry around and mount into an app (or another router) under a prefix: "everything in this bundle lives under `/api`." Think of a labeled tray of routes.
2. **A sub-app** is a whole second `createServer()` app mounted under a prefix — a smaller building inside the bigger one, sharing the door.

Plus two small organizing spellings: **route chains** (one path, many verbs, written fluently) and **param callbacks** (a helper that runs whenever a named blank is captured).

## The Router

```ts
import console from "std/console";
import { createServer, fetch, Router } from "std/network";

const app = createServer();
const router = new Router();

router.get("/item/:id", (req, res) => {
  const id: string = req.params.get("id") ?? "missing";
  res.text("item:" + id);
});
router.get("/plain", (req, res) => { res.text("plain"); });

app.use(router.mountMiddleware("/api"));

app.listen(48233, () => {});
const one = await fetch("http://127.0.0.1:48233/api/item/42");
console.log(one.status + " " + (await one.text()));   // item:42
app.close();
```

Read it slowly:

- `new Router()` makes an empty tray. Router options exist (`new Router({ caseSensitive, strict, mergeParams })`, fields explained below); the no-argument form is the common case.
- `router.get(...)` pins routes into the tray, with the same verbs as an app: `get`, `post`, `put`, `delete`, `patch`, `head`, `options`, `all` (the app-only `any` spelling is `all` here). Array paths and handler arrays work the same way.
- `router.mountMiddleware("/api")` wraps the tray as middleware that only engages at or under `/api` (segment boundary: `/api` matches `/api` and `/api/...`, never `/apix`). While the tray's routes are consulted, the mount prefix is stripped from `req.path` (the tray sees `/item/42`), `req.baseUrl` gains `/api`, and `req.originalUrl` keeps the full address. Passing it to `app.use(...)` mounts the tray.
- Routes added to the tray **after** mounting still work — the mount holds the tray itself, not a copy. (Contrast with sub-apps below, which copy.)

**`router.handler()`** is the other mounting spelling: the tray as plain middleware without prefix stripping (or with path-based filtering only). And `router.use(...)` exists in two forms mirroring the app: `router.use(middleware)` and `router.use("/prefix", middleware)`, plus nesting: `router.use("/sub", childRouter)` mounts one tray inside another.

Honest note on spellings: test-suite experience shows `app.use("/api", router)` as a direct two-argument mount is refused by the current analyzer, while `app.use(router.mountMiddleware("/api"))` is accepted and lowers to the same dispatch. Use the tested spelling.

### Router options: current behavior

`new Router({ caseSensitive, strict, mergeParams })` — three booleans:

- `strict` (default `false`): trailing-slash significance for the tray's routes. This one demonstrably drives matching.
- `caseSensitive` (default `false`): the tray's default is case-insensitive literal matching. The option is accepted in the options object; treat the tray default (forgiving) as the documented behavior.
- `mergeParams` (default `false`): accepted and stored. Nested-tray parameter merging is not visibly different in the current dispatcher for the common cases — do not build on it.

When in doubt, the tray defaults (forgiving case, optional trailing slash) are the behavior to rely on; pin `strict: true` when you specifically need slash significance inside a tray.

## Sub-application mounting

```ts
import { createServer, fetch } from "std/network";

const sub = createServer();
sub.get("/inner", (req, res) => {
  res.text("inner:" + req.app.path() + ":" + sub.path());
});

const app = createServer();
app.use("/api", sub);
app.listen(48670, () => {});

const r = await fetch("http://127.0.0.1:48670/api/inner");
// r.text() is "inner:/api:/api"
```

- `app.use("/api", sub)` (and `app.use(sub)` for the root prefix; `app.mount(prefix, sub)` is a twin spelling) **copies the sub-app's currently registered routes** into the parent with the prefix prepended.
- It is a **mount-time snapshot**: routes pinned on `sub` *after* mounting are not picked up by the parent. This deviates from live-mounting web frameworks — plan accordingly: finish the sub-app's routes, then mount.
- `sub.mountpath` is set to the prefix (readable as a property), and `sub.path()` reports it. Inside a handler, `req.app` is the handling server and `req.app.path()` reports the mount prefix of the sub-app whose route is running (`"/"` at the top level).
- Mounting a `webserver()` routing app (next paragraph) as a sub-app is **not** supported; mount `createServer()` apps.

## The `webserver()` routing app

There is a second app flavor, built for router-first code:

```ts
import { createServer, fetch, webserver } from "std/network";

const app = webserver();          // an app backed by its own Router
app.get("/hello", (req, res) => { res.text("hi"); });
app.listen(48240, () => {});
```

`webserver()` returns an app whose verbs, `use`, `param`, and `route()` delegate to an internal Router; the router is installed into its HTTP server lazily on the first `listen`. It speaks the same settings dialect as `createServer()` apps (the [settings page](../07-errors-settings-and-config/03-settings-trust-proxy-and-views.md) covers the shared surface). Choose `webserver()` when your code is tray-shaped from the start; choose `createServer()` + `Router` when you want the classic app with trays inside it. Both end up dispatching through the same machinery.

## Route chains

```ts
app.route("/items")
  .get((req, res) => { res.text("list"); })
  .post((req, res) => { res.text("create"); })
  .get((req, res) => { res.text("list again"); });
```

`app.route(path)` returns a small chain object; each verb call pins a route for that path and returns the chain for the next call. Handler arrays are accepted in chain verbs too. Chains are pure organization — identical registrations to separate verb calls.

## Param callbacks

```ts
app.param("id", (req, res, next, value) => {
  console.log("captured id: " + value);
  next();
});
app.get("/users/:id", (req, res) => { res.text("user " + req.params.get("id")); });
```

- When a matched route captures a parameter named `id`, every `param("id", ...)` callback runs **before** the route's handler, in capture order, receiving `(req, res, next, value)`.
- A callback that answers ends the request; `next()` advances to the next callback, then the handler. Async callbacks are awaited the same way handlers are.
- Routers have `param` too, scoped to the tray.

Classic uses: loading the named record once (and 404-ing early when it does not exist), or stamping the captured value somewhere shared.

## What mounting does to the request

While a mounted tray or sub-route runs:

- `req.path` is the address **below** the mount (`/item/42`, or `/` at the mount point itself);
- `req.baseUrl` is the accumulated mount prefix (`/api`, or `/api/v1` nested);
- `req.originalUrl` is the full address as received (query included at the top level);
- `req.route` is the matched route's pattern text (for example `"/users/:id"`) — set when a route matches, `""` before.

When the tray falls through without answering, the originals are restored and the parent walk continues. That restore is what lets a mounted tray sit *before* an app-level catch-all without swallowing other addresses.

## Two mount mechanisms, one walk

Sub-app mounting (copy-at-mount) and Router mounting (live tray) feel similar but differ in lifetime: the copy is frozen at mount time, the tray is live. If you add a route to a mounted sub-app and it "does not work," you have met the snapshot. If you add a route to a mounted Router and it works instantly, you have met the live tray. Both are honest behaviors; the docs you are reading now name them so the surprise happens on paper instead of in production.

## Common pitfalls

1. **Mounting a sub-app, then adding routes to it.** Snapshot already taken. Pin first, mount second (or use a Router tray for live growth).
2. **Mounting with the untested `app.use("/api", router)` spelling.** Use `router.mountMiddleware("/api")` with `app.use(...)`.
3. **Expecting tray routes to see the full path.** Inside a mount, `req.path` is stripped; `req.originalUrl`/`req.baseUrl` reconstruct the whole.
4. **Forgetting that a tray route that answers nothing lets the parent walk continue.** Fall-through is a feature — order your mounts deliberately.
5. **Reading `req.app.path()` at the top level and expecting a prefix.** Top level is `"/"`.

## Next step

The [request section](../02-request/index.md) — everything a handler can learn about the request.
