---
title: "Fetching a URL"
---
## Definition

A **URL** (Uniform Resource Locator) is a structured address. Read `https://example.com:8443/path?q=1` component by component:

1. `https` — the scheme. `http` transfers data in plain text; `https` transfers the same data over an encrypted, identity-verified connection (see the [TLS pages](../03-transport/03-tls/index.md)).
2. `example.com` — the **host**: the computer to contact, named as text. DNS translates it to a numeric address before any data is sent.
3. `:8443` — the **port**: the numbered endpoint on that computer. The component may be omitted; the default port is 443 for `https` and 80 for `http`.
4. `/path` — the **resource path** on that computer.
5. `?q=1` — the **query string**: additional named parameters following the question mark.

`fetch(url)` sends a default GET request to that address (GET retrieves a resource; it is the most common method) and returns the response.

## A first fetch, word by word

```ts
import console from "std/console";
import { fetch } from "std/network";

const response = await fetch("https://example.com/");
console.log(response.status);
console.log(response.ok);
console.log(response.statusText);
```

Step by step:

1. `fetch("https://example.com/")` starts the request and immediately returns a **promise**: a placeholder for a response that has not yet arrived. At this moment, no data has been received.
2. **`await`** pauses execution until the operation completes. When the response head arrives (status line and headers), execution resumes and `response` holds the response object. The body may still be in flight (see [reading the response](./03-reading-the-response.md)).
3. `response.status` is the summary number (200, 404, 500, ...). It is the first thing to look at, always.
4. `response.ok` is the handy boolean: `true` exactly when the status is between 200 and 299 inclusive. In other words: "did this basically work?"
5. `response.statusText` is the short phrase the other computer sent next to the number, like `OK` or `Not Found`. It is decorative — humans read it, programs should branch on the number, not the phrase.

## Checking before reading (the habit that matters)

A common first attempt:

```ts
// Common pitfall: trusting the body before checking the status.
const response = await fetch("https://example.com/maybe-missing");
const text = await response.text();
console.log(text);
```

If that address does not exist, `text` is a short "not found" response body, and the program treats an error page as data. The correct sequence checks the status first:

```ts
const response = await fetch("https://example.com/maybe-missing");
if (!response.ok) {
  console.log("request completed with failure status: " + response.status);
} else {
  const text = await response.text();
  console.log(text);
}
```

The distinction to retain: **statuses are answers; rejections are failed requests.** A 404 response resolves the fetch promise — the request completed and the server answered negatively. Only request failures reject: the host name does not resolve, the connection is refused, the request exceeds its timeout, the certificate cannot be trusted, or the address is malformed. [Errors and timeouts](./05-errors-and-timeouts.md) lists every rejection shape.

## Reading the headers

The response also carries **headers**: name/value metadata lines such as `Content-Type: text/html`. In CP3 these are a Fetch `Headers` object. Lookup is case-insensitive: `headers.get("content-type")` and `headers.get("Content-Type")` return the same value:

```ts
const response = await fetch("https://example.com/");
const type = response.headers.get("content-type");
console.log(type === "" ? "no content type sent" : type);
console.log(response.headers.has("etag"));
```

Two details to retain:

- `headers.get(name)` returns an **empty string** when the header is absent; absence is not an error. The test for a missing header is therefore `=== ""`.
- Header values can repeat (a response may carry two `Set-Cookie` headers). `get` returns the combined view; `response.headers.getSetCookie()` returns every `Set-Cookie` value separately, in order. Page 3 describes `entries()` for iterating all headers.

## Final URL and redirect state: `url` and `redirected`

Two further response fields, a string and a boolean:

- `response.url` — the final URL after any redirects. If the server answered with a redirect and fetch followed it, `url` is the final address, which may differ from the address supplied by the caller.
- `response.redirected` — `true` if any redirect was followed.

By default fetch **follows** redirects (up to 20 hops): a response with status 301, 302, 303, 307, or 308 and a `Location` header causes fetch to issue a new request to that address automatically. The next page covers the `redirect` option that changes this behavior, including the rule that a followed 302 response to a POST request is reissued as GET.

## What `await fetch` waits for

For `await fetch(url)`, the sequence is:

1. The name is translated (DNS) — unless it is already a numeric address like `127.0.0.1`.
2. A connection is opened to the host and port (through TLS first, if the address is `https`).
3. The request text is sent (method line, host line, your headers, a blank line, and the body if any).
4. Bytes come back. Fetch parses the **head** first: status line, then header lines, then the blank line that ends the head.
5. At that moment the `await` resumes with the response object. The body continues to arrive into shared state in the background.
6. A reader call (`text()`, `json()`, ...) waits for that state to complete, or rejects if the request fails mid-body.

Step 5 is why checking the status before reading is both correct and prompt:

```ts
const response = await fetch(slowBigDownloadUrl);
console.log("status known already: " + response.status);
const text = await response.text(); // waits for the rest
```

The status is therefore known before the body completes. Checking `ok` first and reading the body second is the documented sequence.

## Incremental decompression

If the server compresses its body, fetch decompresses it *as segments arrive*, not at the end. A 50 MB gzipped response does not remain raw in memory awaiting the final byte; decoded segments enter the body state continuously. Errors mid-stream (a truncated compressed body, a dropped connection) surface when a reader waits: the body state records the error and the reader rejects with it. This is also why aborting mid-body (page 5) errors the body stream rather than the already-delivered response object.

## Common pitfalls

1. **Not checking `ok`.** Treating a 404 page as data. Fix: check `ok` (or `status`) before reading.
2. **Reading twice.** `const a = await res.text(); const b = await res.text();` — the second read rejects: one body, one reader (page 3 explains `clone()`).
3. **Forgetting `await` on the reader.** `const text = response.text();` gives you a promise, not text. Printing it shows a placeholder, not your body.
4. **Expecting fetch to throw on 404.** It will not. 404 is an answer, not an exception. Branch on `ok`.
5. **Using a bare host name with no scheme.** `fetch("example.com")` has no `http://` or `https://` prefix, so fetch cannot determine the protocol, and it rejects. Always include the scheme.

## Next step

[Request options](./02-request-options.md) — asking for more than a plain page: other methods, custom headers, and sending a body of your own.
