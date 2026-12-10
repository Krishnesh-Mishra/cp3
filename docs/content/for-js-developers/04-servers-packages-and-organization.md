---
title: "Servers, packages, and organizing code"
---
## Build an HTTP endpoint

```ts
import { compression, createServer } from "std/network";

const app = createServer();
app.use(compression());

app.get("/health", (req, res): undefined => {
  res.json({ status: "ok" });
});

app.listen(8080);
```

Run the server with `cp3 run` and open `http://localhost:8080/health`. Register middleware before the routes it needs to handle. The health response is below the default compression threshold. For larger responses, `compression()` negotiates Brotli, gzip, or deflate with the client. See [compression options](../standard-library/13-network.md#response-compression and the [networking guide](../standard-library/13-network.md) for HTTPS and server threads.

## Organize code and dependencies

Put shared code in another `.cp3` file, export named symbols, and import them by relative path. Put stable interfaces on exported functions. For a reusable library, scaffold with `cp3 init my-library --yes --type package`, then use `cp3 publish` to produce a `.cp3pak`. Install it into the consuming project with `cp3 install path/to/my-library.cp3pak`. CP3 packages and native libraries have separate import paths. A Node package that depends on V8 or Node APIs needs a CP3 replacement or a native binding.

When a port fails, start with the first diagnostic from `cp3 check`. Use `cp3 run` to verify native linking and runtime behavior. Add tests for external input shapes, numeric limits, and error paths as you move each module across. See [modules](../language/06-modules-and-errors/01-modules.md), [packages](../cli-and-compiler/12-packages.md), and [diagnostics](../cli-and-compiler/06-diagnostics.md).
