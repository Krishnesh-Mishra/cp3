---
title: "Fetch"
---
## Definition

`fetch` sends an HTTP request to a URL and returns the response. The result has two stages: the response head (status line and headers) resolves the `fetch` promise, and the body is then read through reader methods.

One distinction governs this section: a response with an **error status** (for example 404) is a completed request with a negative answer, and the promise resolves normally. A **failed request** (unresolvable host, refused connection, timeout, untrusted certificate) rejects the promise. Checking the status before reading the body is therefore part of every correct fetch call.

## A first fetch

The following shape applies to nearly every fetch in practice:

```ts
import console from "std/console";
import { fetch } from "std/network";

const response = await fetch("https://example.com/");
console.log(response.status);
console.log(response.ok);
const text = await response.text();
console.log(text.slice(0, 60));
```

Step by step:

1. `await fetch("https://example.com/")` — send the request and wait for the response head. **Await** pauses execution until the operation completes. `fetch` returns a **promise**: a placeholder for a response that has not yet arrived. Awaiting it yields the response object.
2. `response.status` — the numeric status code. 200 indicates success. 404 indicates that the addressed resource does not exist on the server. 500 indicates a server-side failure.
3. `response.ok` — a boolean shortcut: `true` exactly when the status is in the 200–299 range. Check `ok` before reading the body.
4. `await response.text()` — read the complete body as text. The body arrives in chunks while the response streams in; `text()` waits for completion and returns the assembled string.

In summary: `fetch` delivers the status and headers first; the reader calls (`text()`, `json()`, and the other readers on page 3) deliver the complete body.

## Contents of this section

Read in order; each page assumes the previous ones:

1. [Fetching a URL](./01-fetching-a-url.md) — the await, the status, and `ok`, slowly
2. [Request options](./02-request-options.md) — asking for something other than a plain page: other methods, headers, a body
3. [Reading the response](./03-reading-the-response.md) — every way to read a body, and the one-read rule
4. [Fetch with a Request object](./04-fetch-with-a-request-object.md) — building the question first, in a named object
5. [Errors and timeouts](./05-errors-and-timeouts.md) — what makes `fetch` reject, and how to stop waiting politely

## Two promises, not one (read this before page 3)

A `fetch` call involves two waits, and confusing them causes real bugs:

- The **first wait** ends when the response head (status line plus headers) arrives. At that point `await fetch(...)` yields the response object. The body may still be in flight.
- The **second wait** ends when the *body* is complete. The reader calls wait for this.

Practical consequence: this is correct and common —

```ts
const response = await fetch(url);
if (!response.ok) {
  console.log("no good, status " + response.status);
} else {
  const text = await response.text();
}
```

—and this is a common mistake: assuming a resolved `fetch` means the body is already here. It is not. The readers handle the waiting for you; you only need to know that they are doing it.

## What fetch sends

You do not write the raw request text yourself. `fetch` writes it, and it owns these lines:

1. The request line: method, address, and HTTP version.
2. A `Host:` line naming the computer.
3. `Accept: */*` — "any kind of answer is fine."
4. `Connection: close` — one request per connection. CP3's fetch does not reuse connections across calls; each `fetch` call opens its own connection.
5. `Accept-Encoding: gzip, deflate, br` — the client advertises the content codings it can decode. If a custom `Accept-Encoding` header is supplied in the options, that value is sent instead.

Four header names are owned by fetch and are skipped if supplied by the caller: `host`, `content-length`, `connection`, and `transfer-encoding`. Fetch computes these itself because an incorrect content length corrupts request framing.

The response side is handled symmetrically: if the server compresses its body (gzip, deflate, or Brotli), fetch decompresses it incrementally on receipt. Reader methods always observe the decompressed bytes. The [server compression page](../02-server/04-middleware/01-compression.md) describes the server half.

## Where the body is stored

Internally, a fetch response body is shared streaming state. The transport appends decoded segments as they arrive; a reader claims the body and waits for completion; the streaming form (`response.body`) consumes the same segments incrementally. This design is the reason for the one-reader rule (page 3) and for `clone()` (page 4): two readers cannot both own one stream. A second `text()` call after the body was claimed rejects with "body already used."

## Next step

[Fetching a URL](./01-fetching-a-url.md) — the first page in full detail, with no step omitted.
