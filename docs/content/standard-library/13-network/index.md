---
title: "Networking"
---
## Definition

Networking is the exchange of messages between programs, typically on different computers. This chapter covers four forms of that exchange:

- **Client requests** — the [fetch section](./01-fetch/index.md). A program sends a request to another computer and reads the response.
- **Server responses** — the [server section](./02-server/index.md). A program listens for incoming requests and produces responses.
- **Transport protocols** — the [transport section](./03-transport/index.md): TCP, UDP, TLS, and DNS, underneath both of the above.
- **Persistent bidirectional connections** — [WebSocket](./04-websocket/index.md): both sides may send at any moment over a connection that remains open, rather than exchanging one request and one response at a time.

In summary: fetch issues requests, a server produces responses, transport carries the bytes, and WebSocket maintains an open bidirectional connection.

## Terminology

The following terms recur throughout the chapter:

1. **Request** — the message sent to another computer. A request specifies an address, an operation (method), and optionally a body.
2. **Response** — the message returned. A response consists of a status, a set of headers, and a body.
3. **Header** — a metadata line of the form `name: value`, distinct from the body. Headers describe the body and the message; for example, a header may state that the body is JSON text, or that the body is already compressed and must not be compressed again.
4. **Body** — the principal content of a request or response. The term *payload* denotes the same content; this chapter uses *body*. Headers are the metadata surrounding it.
5. **Status** — a short numeric code summarizing the outcome of a request. 200 indicates success. 404 indicates that the addressed resource does not exist. 500 indicates a server-side failure.
6. **Port** — a numbered endpoint on a computer. A computer has one network address and multiple ports, so that distinct programs can each listen on their own port. Port 8080 is a common choice for test servers.
7. **Host** — the computer addressed by a request, usually named by text such as `example.com` and translated to a numeric address by DNS.
8. **DNS** (Domain Name System) — the name resolution system. DNS translates a name such as `example.com` into a numeric address such as `93.184.216.34`.
9. **Socket** — an open connection endpoint: a live path between two programs, through one port on each side. The TCP and UDP pages use this term in its precise sense.
10. **Timeout** — a deadline expressed in milliseconds, after which an operation is abandoned. Without a timeout, a request to a computer that never responds remains pending indefinitely.

Each page also defines its terms at first use. This list records the chapter-wide vocabulary in one place.

## How to use this chapter

Read the chapter in order. The order is a learning order, not only a table of contents:

1. [Fetch](./01-fetch/index.md) — issuing requests to other computers. This section is the entry point.
2. [Server](./02-server/index.md) — producing responses and accepting requests, using the same vocabulary (request, response, headers, status).
3. [Transport](./03-transport/index.md) — TCP, UDP, TLS, and DNS, for programs that operate below the HTTP layer.
4. [WebSocket](./04-websocket/index.md) — persistent bidirectional connections, for live updates.

**Prerequisites:** the [file system chapter](/standard-library/04-fs/) (for serving files and reading certificates from disk), the [JSON chapter](/standard-library/09-json/) (`res.json`, `req.json` and `response.json` all speak JSON), the [Buffer chapter](/language/17-buffers-and-binary-data/) (binary bodies are represented as Buffers), and the [collections chapter](/standard-library/12-collections/) (headers, query strings, and route parameters are Maps). You also need `console` printing, taught in the [console chapter](/standard-library/01-console/): every example prints with `console.log`, imported as `import console from "std/console";`.

## Imports

Everything in this chapter comes from one module name, `std/network`. The common spellings are named imports:

```ts
import { fetch, createServer, WebSocket, WebSocketServer, lookup, tls } from "std/network";
```

There is also a default-import spelling, `import network from "std/network";`, after which `network.fetch(...)` and `network.lookup(...)` work the same way. This chapter uses named imports because they are the clearest to read: each name you use was explicitly asked for on the import line.

Two rules apply on every page:

- **Check the status.** A request that reaches the other computer and gets a 404 back is *not* a failure of your fetch. `fetch` only rejects (fails loudly) when the request itself fails: no such host, connection refused, timeout, bad certificate. A response with an error status is still a completed request. This distinction is the single most common confusion in networking, and the fetch section spends a whole page on it.
- **Close what is opened.** A listening server or an open socket keeps the program alive. That behavior is correct — a serving program remains running while it serves — but short test programs must close their servers and sockets, or the process remains active indefinitely. Every example in this chapter that starts a server or socket also closes it, or states why it remains open deliberately.

## What is in this chapter

### Fetch — asking

- [Fetching a URL](./01-fetch/01-fetching-a-url.md) — your first request, the `await`, and reading `status` and `ok`
- [Request options](./01-fetch/02-request-options.md) — method, headers, body, and the rest of the options object, field by field
- [Reading the response](./01-fetch/03-reading-the-response.md) — text, JSON, bytes, Blob, form data, and streaming reads
- [Fetch with a Request object](./01-fetch/04-fetch-with-a-request-object.md) — building the request first, then sending it
- [Errors and timeouts](./01-fetch/05-errors-and-timeouts.md) — what rejects, what resolves, and how to stop waiting

### Server — answering

- [The server](./02-server/index.md) — making a server, listening on a port, and the shape of a handler
- [Routing](./02-server/01-routing/index.md) — matching addresses to handlers, parameters, and options
- [Request](./02-server/02-request/index.md) — everything a handler can learn about the visitor
- [Response](./02-server/03-response/index.md) — everything a handler can say back
- [Middleware](./02-server/04-middleware/index.md) — helpers that run before your handler: compression, CORS, static files, body limits, and writing your own
- [Cookies](./02-server/05-cookies/index.md) — small named notes a server asks a browser to keep and bring back
- [Body parsing](./02-server/06-body-parsing/index.md) — turning an incoming body into a ready-to-use value
- [Errors, settings, and config](./02-server/07-errors-settings-and-config/index.md) — the 500 path, `onError`, and the `createServer({...})` options
- [WebSockets on the server](./02-server/08-websockets-on-the-server.md) — upgrading a server request into a live connection

### Transport — carrying

- [Transport](./03-transport/index.md) — when to drop below fetch and the server
- [TCP](./03-transport/01-tcp/index.md) — the reliable byte stream, client and server
- [UDP](./03-transport/02-udp/index.md) — fire-and-forget packets
- [TLS](./03-transport/03-tls/index.md) — the lockbox layer: certificates, trust, and failing closed
- [DNS](./03-transport/04-dns/index.md) — turning names into addresses yourself

### WebSocket — staying connected

- [WebSocket](./04-websocket/index.md) — the always-open line, and how the section is organized
- [The client](./04-websocket/01-the-client.md) — connecting, sending, and the ready-state machine
- [The server](./04-websocket/02-the-server.md) — accepting connections and broadcasting
- [Messages, frames, and pings](./04-websocket/03-messages-frames-and-pings.md) — what is transmitted on the wire, and the honest compression story

## Related chapters

- [File system](/standard-library/04-fs/) — `sendFile`, static files, and certificate files all read from disk
- [JSON](/standard-library/09-json/) — the payload format behind `json()` on both sides
- [Buffer](/language/17-buffers-and-binary-data/) — `Buffer`, `Blob`, and `File`, the binary body types
- [URL](/standard-library/19-url/) and [URL extensions](/standard-library/24-url-extensions/) — how addresses are parsed and built
- [I/O readiness](/package-management/03-native-libraries/04-async-native-io/) — the lower reactor primitives for programs that already own a socket
- [Cryptography](/standard-library/10-crypto/) — hashing and signing, cousins of the TLS machinery
