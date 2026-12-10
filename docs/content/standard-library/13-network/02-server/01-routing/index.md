---
title: "Routing"
---
## Definition

**Routing** is the matching of incoming requests to handlers. Each request carries a method and a path (for example `GET /users/42`). The server examines its registered routes in order; the first route whose method matches and whose pattern matches the path is invoked. If that handler calls `next()` instead of responding, examination continues with the next route. If examination ends without a response, the server replies 404 `not found`.

Routing therefore consists of three components:

1. **The pattern** — the route definition: literal segments, named parameters (`:name`), catch-alls, and, in the extended form, regular expressions.
2. **The parameters** — the values captured by the pattern, delivered to the handler as `req.params`.
3. **The order** — routes are examined in registration order. Order alone determines which handler runs when several routes could match.

## Basic routing

```ts
import { createServer } from "std/network";

const app = createServer();

app.get("/health", (req, res) => { res.text("ok"); });
app.post("/items", (req, res) => { res.status(201).text("made"); });
app.get("/items/:id", (req, res) => {
  const id = req.params.get("id");
  res.text("item " + id);
});
```

- `"/health"` is a **literal** pattern: it matches only that exact address (for GET requests).
- `"/items/:id"` has a **parameter**: `:id` swallows exactly one path segment (one chunk between slashes) and stores it under the name `id`. `GET /items/42` matches with `req.params.get("id")` giving `"42"`.
- A request with the right address but the wrong verb does not match (a GET to `/items` gets whatever the walk finds next — usually the 404).

[Path patterns](./01-path-patterns.md) defines every pattern form.

## Chain forms

**Route chains** — one route, several verbs, written as a fluent chain:

```ts
app.route("/items")
  .get((req, res) => { res.text("list"); })
  .post((req, res) => { res.text("create"); });
```

**Handler arrays** — several handlers for one route, run in order; each passes the request on with `next()`:

```ts
app.get("/multi", [
  (req, res, next) => { res.header("x-step", "1"); next(); },
  (req, res) => { res.text("steps:" + res.get("x-step")); },
]);
```

**Array paths** — one handler, several route wordings:

```ts
app.get(["/a1", "/a2"], (req, res) => { res.text("arr"); });
```

**Parameter callbacks** — a helper that runs whenever a named parameter appears, before the matched handler:

```ts
app.param("id", (req, res, next, value) => {
  console.log("id seen: " + value);
  next();
});
```

[Router, sub-apps, and chains](./03-router-sub-apps-and-chains.md) covers all of these plus the mountable `Router`.

## The extended forms (regex paths and per-route options)

CP3 has a second, settings-aware routing engine for three spellings:

1. A **regular-expression path**: `app.get(/\/commits\/(\d+)/, handler)`.
2. An **array-literal path** mixing strings and regexes: `app.get(["/a", /.../], handler)` — elements tried in order, first match wins.
3. **Per-route options** as a middle argument: `app.get(path, { caseSensitive: true, strict: true }, handler)`.

Plain string paths with a single handler keep the classic engine. [Route options, regex paths, and settings](./02-route-options-regex-and-settings.md) explains the two engines honestly — including which defaults each one carries, because they differ.

## Contents of this sub-section

1. [Path patterns](./01-path-patterns.md) — literals, `:name`, `:name?`, wildcards, `:name(regex)`
2. [Route options, regex paths, and settings](./02-route-options-regex-and-settings.md) — `caseSensitive`, `strict`, the app settings, and when each engine runs
3. [Router, sub-apps, and chains](./03-router-sub-apps-and-chains.md) — the mountable Router, sub-app mounting, `route()`, `param()`

## Common pitfalls

1. **Pinning a catch-all first.** `app.use(...)` or `app.get("*", ...)` at the top shadows everything below when it answers. Order is destiny.
2. **Expecting `next()` to be required to move on.** A handler that answers nothing and calls nothing lets the walk continue anyway in CP3's dispatcher; `next()` is how you pass *deliberately* (and how async middleware orders work after it). Details in the [middleware index](../04-middleware/index.md).
3. **Reading a param that the pattern never captured.** `req.params.get("id")` on a literal route returns `""`. The name in the route and the name in the code must agree.
4. **Assuming a trailing slash or different body case still matches a plain route.** Plain routes match literally — case and trailing slash included. See page 2 for the options that relax this, and for which routes they apply to.
5. **Forgetting the verb.** `POST /items/42` does not match `app.get("/items/:id", ...)`. It falls through to 404 unless another route answers.

## Next step

[Path patterns](./01-path-patterns.md) — every route wording, slowly.
