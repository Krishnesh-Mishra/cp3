---
title: "Build an HTTP endpoint"
---
No Express import: `createServer` from `std/network` is the framework. Middleware (functions that run before the route handler) and routes (`get`/`post`) register in order.

```ts
import { compression, createServer } from "std/network";
import console from "std/console";

const app = createServer();
app.use(compression());

app.get("/health", (req, res): undefined => {
  res.json({ status: "ok" });
});

interface EchoRequest {
  message: string;
}

app.post("/echo", async (req, res): Promise<undefined> => {
  const body = await req.json<EchoRequest>();
  res.json({ echo: body.message });
  return undefined;
});

app.listen(8080, () => {
  console.log("listening on http://localhost:8080");
});
```

Run with `cp3 run`, then open `http://localhost:8080/health`.

| JS / Express habit | CP3 |
| --- | --- |
| `app.use(mw)` before routes | Same: registration order is run order; put logging/compression first, a final `app.use(...)` last as the 404 fallback |
| `req.params.name` | `req.params.get("name")` - route paths like `/greet/:name` |
| `req.query.get("a")` | Same |
| `await req.json()` then cast | `await req.json<T>()` - typed body; a malformed or incorrectly shaped body fails that one request, and the server continues running |
| `res.json(obj)`, `res.json(obj, 400)`, `res.text("ok")`, `res.status(404)` | Same names on the CP3 response object |
| `compression()` middleware | `import { compression } from "std/network"`; register before the routes it should handle, and pass options such as `compression({ threshold: 0 })` when needed. Responses negotiate Brotli/gzip/deflate from the `Accept-Encoding` header sent by the client |
| Sync handler type | Annotate `: undefined`, or `async ... : Promise<undefined>` |

Threading: `createServer({ threads: n })` exists as an option (one event loop per thread); the value must be an integer permitted by the project numeric mode. See the standard-library networking page before selecting a thread count.

**Next:** [Modules and packages](./02-modules-and-packages.md).
