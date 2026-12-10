---
title: "Settings, trust proxy, and views"
---
## Definition

Construction config (previous page) furnishes the room once. **Settings** are the labeled dials on the wall you can turn any time (`app.set(...)`), the **trust-proxy** rules are one dial with real security weight, and **views** are how `res.render` finds templates. This page teaches the dials, the trust walk, and rendering — in that order.

## The settings table: `set`, `get`, `enable`, `disable`

```ts
const app = createServer();

app.set("view engine", "html");        // chainable
app.set("views", ".");
app.enable("strict routing");
app.disable("strict routing");
const on: boolean = app.enabled("strict routing");
const off: boolean = app.disabled("strict routing");
const engine: string = app.get("view engine");  // one-argument read (not the route verb!)
```

- **`app.set(name, value)`** stores a scalar and returns the app: string, number, boolean, null, or a string array. Function-valued settings are not supported.
- **`app.get(name)`** with **one** argument reads a setting back (missing reads answer the empty/null setting value). Two-argument `app.get(path, handler)` remains the route verb — arity decides which `get` you meant.
- **`enable`/`disable`** are boolean shorthand for any key; **`enabled`/`disabled`** read booleans back.
- Defaults already in the table: `env` is `"development"`, `views` is `"./views"`, `x-powered-by` is `true`, `etag` is `"weak"`, `json spaces` is `0`, `subdomain offset` is `2`, `trust proxy` is `false`, both routing switches are `false`. Stored-verbatim keys (anything you invent) round-request through `get` — storage is not enforcement; only the consumed keys below *do* things.

### The consumed keys (the ones that change behavior)

| Key | Consumed by | Form |
| --- | --- | --- |
| `"secret"` | cookie signing (cookies section) | string |
| `"case sensitive routing"`, `"strict routing"` | extended route matching (routing page 2), snapshotted at registration | boolean |
| `"trust proxy"` | `req.ip` / `req.ips` / `req.protocol` resolution (below) | rich forms below |
| `"views"`, `"view engine"` | `res.render` / `app.render` (views below) | directory / engine name |

## Trust proxy: who do you believe about the visitor's address?

### Rationale

Apps often sit behind a **proxy** (a front door operated by someone else — a cloud load balancer, a CDN). The direct socket then shows the *proxy's* address, not the visitor's. Proxies kindly attach notes: `X-Forwarded-For: <visitor>, <proxy1>, ...` (the chain, leftmost = original visitor) and `X-Forwarded-Proto: https` (how the visitor reached the proxy).

Believing those notes blindly is a security hole: any visitor can write their own fake notes. **Trust proxy** rules say which hops you believe. The walk, simplified:

1. Start at the socket peer (the last hop — physically certain).
2. Walk the forwarded chain **right to left** (nearest first): while the current hop is *trusted* by your rules, keep walking left.
3. Stop at the first **untrusted** hop: that is `req.ip` (the client you will believe). `req.ips` is the whole resolved chain, client first.
4. `req.protocol` follows the same trust: a trusted chain's left-most `X-Forwarded-Proto` decides (`"https"`), else the connection's own scheme.

### The accepted forms (settings spelling)

```ts
app.set("trust proxy", true);                          // trust every hop (All)
app.set("trust proxy", false);                         // trust none (default)
app.set("trust proxy", 2);                             // trust the nearest 2 hops
app.set("trust proxy", "loopback");                    // loopback peers
app.set("trust proxy", "linklocal");                   // 169.254.0.0/16, fe80::/10
app.set("trust proxy", "uniquelocal");                 // private ranges (10/8, 172.16/12, 192.168/16, fc00::/7)
app.set("trust proxy", "trust all");                   // = true (also spelled "all")
app.set("trust proxy", "10.0.0.0/8");                  // one CIDR (comma lists allowed)
app.set("trust proxy", ["127.0.0.0/8", "10.0.0.0/8"]);  // CIDR / bare-address / named-range list
```

- **Boolean:** `true` trusts all hops; `false` (default) trusts none — forwarded notes are ignored entirely.
- **Hop count** (number, or a digit string like `"1"`): trust that many nearest hops; the next one out is the client.
- **Named ranges:** `loopback` (127.0.0.0/8, ::1), `linklocal`, `uniquelocal`, `trust all`/`all`. Any *other* string behaves as `false` — including a bare hostname, which is never a trust rule.
- **CIDR strings and lists:** entries may be CIDRs (`"10.0.0.0/8"`), bare addresses (single-host routes), or named ranges; a hop is trusted when it falls in *any* entry. One comma-separated CIDR string works like the list form.
- **Function form is unsupported** (frameworks accept a predicate function; CP3 settings hold scalars only).

The test-proven canonical example — chain `203.0.113.9` (client) → `10.1.2.3` (trusted) → socket `127.0.0.1` (trusted), rules `["127.0.0.0/8", "10.0.0.0/8"]`: `req.ip` resolves to `203.0.113.9` (first untrusted), `req.ips` lists all three client-first. Probe it in tests with `curl -H "X-Forwarded-For: 203.0.113.9, 10.1.2.3"`.

### Config spelling vs settings spelling (do not confuse)

- `createServer({ trustProxy: true })` — boolean only; drives `req.protocol` (left-most forwarded proto). Simple on/off for "I am behind one trusted TLS terminator."
- `app.set("trust proxy", ...)` — the rich rules; drives `req.ip`, `req.ips`, *and* protocol resolution through the chain walk.

Security guidance, plainly: trust the fewest hops you must (loopback/private CIDRs for known infrastructure), never `trust all` on the open internet, and remember the walk only helps if your *direct peer* is a proxy you operate — otherwise forwarded headers are visitor graffiti and must be ignored (`false`).

## Views: engines, locals, and rendering

### Registering an engine

```ts
const app = createServer();   // settings surface is shared with webserver() apps
app.engine("html", (file, options) => {
  return "<h1>rendered</h1>";
});
app.set("view engine", "html");
app.set("views", ".");
```

- `app.engine(ext, fn)` registers a template function for an extension; `"html"` and `".html"` name the same engine. `fn(file, options)` receives the resolved template path and the merged locals bag, and returns the HTML string. Throwing inside the engine fails that render (the request takes the error path). Chainable.
- `"view engine"` setting names the default extension when a view name carries none; `"views"` is the template directory (default `"./views"`).

### Locals bags: defaults that flow into every render

```ts
app.locals.title = "Hello";                 // app-wide defaults

app.get("/page", (req, res) => {
  res.locals.extra = "E";                   // per-request bag (fresh every knock)
  res.render("page", { name: "World" });    // render-time options win
});
```

- `app.locals` — the app-wide bag (open object: any property). Visible to every render on this server.
- `res.locals` — a **fresh bag per request**. Safe for per-request data (current user, flags); nothing leaks between requests.
- **Merge order** (later wins): `app.locals` under `res.locals` under render options.
- `app.render(view, options?)` renders *without sending* and returns the HTML string (for composing answers yourself). `res.render(view, locals?)` is the terminal sender (`text/html`, previous section).

### With no engine registered

`res.render("hello")` serves the file `<views>/hello.html` **as-is** (still `text/html`). There is no built-in template syntax (no `{{…}}` interpolation) without an engine — templates are whatever your registered function does with the file.

## `webserver()` apps share this surface

A `webserver()` routing app (routing section) answers the same settings dialect — `set`/`get`/`engine`/`locals`/`render`, chainable setters, same consumed keys. One settings implementation backs both app flavors, and a server created by `createServer()` carries a settings shim so `req.app`-scoped renders resolve the handling app's engines/locals. Code written against settings therefore ports between the two flavors by changing the constructor only.

## Snapshots vs live settings

Routing switches snapshot at route registration (previous section), but trust-proxy and views settings are consulted **per request / per render** — turning them mid-flight takes effect on the next request. That asymmetry is deliberate: routes are compiled at registration (matching must be stable), while identity/rendering inputs are runtime facts. If a routing switch "does nothing," you set it after pinning routes; if a trust rule "does nothing," you set the wrong spelling (config bool vs settings) or the chain's first hop was already untrusted.

## Common pitfalls

1. **`app.get("x")` confusion.** One argument = settings read; two = route. Arity chooses.
2. **`trustProxy` string in config.** Boolean only there; rich forms via `app.set("trust proxy", ...)`.
3. **`"trust all"` on internet-facing apps.** Visitor graffiti becomes identity. Trust narrowly.
4. **Hostname trust rules.** Other strings behave as `false`. CIDRs, bare IPs, named ranges only.
5. **Function-valued settings.** Scalars only (string/number/boolean/null/string[]).
6. **Expecting built-in `{{…}}` templating.** No engine = file served as-is. Register `app.engine` for transformation.
7. **Leaking per-request data into `app.locals`.** It is shared and persistent; per-request data belongs in `res.locals`.

## Next step

[WebSockets on the server](../08-websockets-on-the-server.md) — upgrading requests into staying-open lines.
