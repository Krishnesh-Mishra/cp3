---
title: "Request"
---
## Definition

All information known about an incoming request is delivered to the handler in a single object: **`req`**.

Its contents divide into two groups:

- **Request data:** the method (`req.method`), the path (`req.path`), the parameters captured by the matched route (`req.params`), the query parameters (`req.query`), the headers (`req.headers`), and the body that accompanied the request ([page 2](./02-reading-the-body.md)).
- **Dispatch data:** the client address (`req.ip`), the scheme (`req.protocol`), the matched route pattern (`req.route`), and helpers for common questions (for example, whether the request is JSON, or which byte range it requests).

This section covers `req` in three parts: the core fields, the body, and the helper methods.

## Core fields

```ts
app.get("/users/:id", (req, res) => {
  console.log(req.method);                 // "GET"
  console.log(req.path);                   // "/users/42" (query already split off)
  console.log(req.params.get("id"));       // "42"
  console.log(req.query.get("tab"));       // from ?tab=posts
  console.log(req.headers.get("x-probe")); // header names are lower-cased
  console.log(req.ip);                     // who knocked
  console.log(req.protocol);               // "http" or "https"
  res.text("done");
});
```

The test suites use one consistent pattern: when a key might be absent, the fallback is written into the read itself — `req.params.get("id") ?? "missing"`. And one trap to avoid: header names arrive **lower-cased** in these Maps, so always ask in lower case (`"content-type"`, not `"Content-Type"`). Asking in mixed case on the server side is a classic silent-empty bug. (Fetch-side `Headers` objects are case-insensitive; server-side Maps are not.)

## Contents of this sub-section

1. [The request object](./01-the-request-object.md) — method, path, params, query, headers, cookies, ip, protocol, route, baseUrl/originalUrl
2. [Reading the body](./02-reading-the-body.md) — `req.body` streaming, `req.text()` / `req.json<T>()` / `req.formData()` buffered readers, and headers-time dispatch
3. [Request helpers](./03-request-helpers.md) — `get`/`header`, `host`/`hostname`, `ips`, `url`, `range`, `is`/`accepts`, `secure`, `subdomains`, `fresh`, `xhr`

Next: the [response section](../03-response/index.md) — response construction in full.
