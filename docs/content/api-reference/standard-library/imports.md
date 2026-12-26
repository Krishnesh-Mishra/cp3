---
title: "Module imports"
---

A **module specifier** is the string following `from`. A default import binds the module's default export to one local name. A named import selects declarations from the module's export list.

```ts
import console from "std/console";
import { env } from "std/env";

console.log(env.has("PORT"));
```

## Registered modules

The default column indicates whether the module provides a default export. The named exports column lists the identifiers available inside braces. A default module's methods are accessed on its imported value.

| Specifier | Default | Named exports |
| --- | --- | --- |
| `std/console` | Yes | — |
| `std/json` | Yes | — |
| `std/math` | Yes | — |
| `std/fs` | Yes | — |
| `std/io` | Yes | — |
| `std/date` | Yes | — |
| `std/process` | Yes | — |
| `std/path` | Yes | — |
| `std/os` | Yes | — |
| `std/crypto` | Yes | — |
| `std/network` | Yes | `fetch`, `lookupAll`, `lookup`, `WebSocket`, `WebSocketServer`, `createServer`, `tls`, `Headers`, `Request`, `Response`, `FormData`, `AbortSignal`, `AbortController`, `static`, `cors`, `bodyLimit`, `compression`, `Router`, `webserver`, `cookieParser`, `json`, `urlencoded`, `text`, `raw`, `multipart`, `createTcpServer`, `connectTcp`, `TcpServer`, `TcpSocket`, `createUdpSocket`, `UdpSocket`, `createTlsServer`, `connectTls`, `TlsServer`, `TlsSocket` |
| `std/network/fetch` | No | `fetch`, `Headers`, `Request`, `Response`, `FormData`, `AbortSignal`, `AbortController` |
| `std/network/websocket` | No | `WebSocket`, `WebSocketServer` |
| `std/network/server` | No | `createServer`, `tls`, `Router`, `webserver` |
| `std/network/middleware` | No | `static`, `cors`, `bodyLimit`, `compression`, `cookieParser`, `json`, `urlencoded`, `text`, `raw`, `multipart` |
| `std/network/transport` | No | `lookup`, `lookupAll`, `createTcpServer`, `connectTcp`, `TcpServer`, `TcpSocket`, `createUdpSocket`, `UdpSocket`, `createTlsServer`, `connectTls`, `TlsServer`, `TlsSocket`, `tls` |
| `std/env` | No | `env` |
| `std/collections` | No | `Map`, `Set`, `LRUCache`, `Queue`, `Stack`, `PriorityQueue`, `RingBuffer`, `BitSet`, `MultiMap`, `ConcurrentMap` |
| `std/url` | Yes | `URL`, `URLSearchParams` |
| `std/time` | Yes | — |
| `std/hash` | Yes | — |
| `std/concurrency` | No | `Worker`, `Thread`, `parallel`, `SharedResource`, `SharedArrayBuffer`, `SharedArray`, `Atomics`, `MessageChannel`, `MessagePort`, `BroadcastChannel` |
| `std/text` | No | `TextEncoder`, `TextDecoder` |
| `std/readline` | Yes | — |
| `std/network/types` | Yes | `WebSocket`, `WebSocketServer`, `Headers`, `Request`, `Response`, `FormData`, `AbortSignal`, `Router`, `TlsSocket`, `TlsServer`, `TcpSocket`, `TcpServer`, `UdpSocket` |
| `std/url/types` | Yes | `URL`, `URLSearchParams` |
| `std/date/types` | Yes | `Date` |
| `std/text/types` | No | `TextEncoder`, `TextDecoder` |

## Selecting network declarations

`std/network` exposes the complete networking interface. The more specific specifiers select declarations by protocol or role. For example, `import { fetch } from "std/network/fetch";` binds the request function, while `import { createServer } from "std/network/server";` binds the server factory. Both declarations are also exported by `std/network`.

The `/types` entries expose names for annotations. Import the runtime module when constructing a value or invoking an operation.

## Built-in values

`Buffer`, `Blob`, `File`, `EventEmitter` and typed arrays are available directly. Import `Map` and `Set` from [`std/collections`](./collections.md). See the [language API reference](../language-apis/00-overview.md) and [binary data](./buffer.md).

[CP3601](../error-codes/60-modules/cp3601.md) describes an unresolved module. [CP3304](../error-codes/30-names/cp3304.md) concerns a missing export from a resolved module.
