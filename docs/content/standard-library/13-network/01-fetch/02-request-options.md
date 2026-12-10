---
title: "Request options"
---
## Definition

A plain `fetch(url)` asks a plain GET request: "**GET** this address, please, and show me the answer."

Often you need a less default question:

- "**POST** this data to that address" (send a form, create a record).
- "Here is a note to attach to the request" (a custom header, like an ID badge).
- "Here is the body itself" (a **body**: the content you are sending).

All of that rides in a second argument: an **options object** (called the *init* in fetch vocabulary). This page goes through every field the compiler accepts, one at a time, in plain words. Fields you omit keep their defaults; you only write the ones you mean.

## The shape, and the two header spellings that matter

```ts
const response = await fetch(url, {
  method: "POST",
  headers: myHeaders,   // a Map<string, string> OR a Headers object
  body: "the letter",
});
```

**Headers have two accepted spellings, and one trap:**

- A `Map<string, string>` from `std/collections` — the documented spelling:

```ts
import { Map } from "std/collections";

const headers = new Map<string, string>();
headers.set("x-probe", "yes");
headers.set("content-type", "application/json");
const response = await fetch(url, { headers });
```

- Or a Fetch `Headers` object (explained in [reading the response](./03-reading-the-response.md)) — fetch accepts it and flattens it to the same lines.
- **The trap:** a plain object literal like `{ headers: { "x-probe": "yes" } }` is a *type error* in CP3. This is deliberate: the Map is the documented surface, and the compiler tells you at the use site instead of silently sending nothing. If you see that error, build a Map (four lines, above) — do not fight it.

Fetch writes one `Name: value` line per header entry. Four names are **owned by fetch** and yours are skipped if you try: `host`, `content-length`, `connection`, `transfer-encoding`. Fetch computes those itself because a wrong value corrupts the body. This is protection, not stubbornness.

## Every field, one by one

### `method` — which verb

- **What it is:** the first word of the question. `GET` means *read*. `POST` means *send/create*. `PUT` replaces, `PATCH` amends, `DELETE` removes, `HEAD` asks for headers only.
- **Default:** `"GET"`.
- **Notes:** CP3 sends the word as you spell it (the transport upper-cases method names for its redirect decisions). The server side matches the method exactly, so spell it in capitals.
- **Common pitfall:** sending a body with GET and wondering why the other side ignores it. Some servers discard GET bodies. Use POST when you carry a body.

### `body` — the body you are sending

The body is the content of your request. CP3 accepts several kinds, and picks the right handling by the value's type:

1. **A string** — sent as-is, UTF-8 bytes. The workhorse for JSON text and plain text:

```ts
await fetch(url, { method: "POST", body: "{\"hello\": \"world\"}" });
```

(You would normally build JSON text with the [JSON chapter](/standard-library/09-json/), not by hand.)

2. **A `Buffer`** (from `std/data`) — raw bytes, exactly:

```ts
import { Buffer } from "std/data";
await fetch(url, { method: "POST", body: Buffer.from("raw bytes") });
```

3. **A `Blob` or `File`** (from `std/data`) — the bytes ride along; if you did not set a `content-type` header yourself and the Blob has a type, fetch pins `Content-Type` from the Blob's type for you.
4. **`URLSearchParams`** (from `std/url`) — serialized to `a=1&b=2` form text, with `Content-Type: application/x-www-form-urlencoded` added if you did not set one. This is the classic HTML form spelling.
5. **`FormData`** (from `std/network`) — encoded as `multipart/form-data` (the multi-part spelling web forms use for uploads). Fetch chooses a boundary string and sets the matching `Content-Type` header itself. See the [Request object page](./04-fetch-with-a-request-object.md) for building one.
6. **A stream** (a file read stream from `std/fs`, or a response body stream) — sent chunk by chunk as `Transfer-Encoding: chunked`, **and this form requires one extra field**: `duplex: "half"` (see below). Without it, fetch rejects immediately, before any traffic.

With any non-streaming body, fetch sets `Content-Length` itself (the byte count). You never count bytes by hand; mismatched counts are how bodies get corrupted.

### `timeout` — the give-up deadline

- **What it is:** milliseconds. If the request (including the TLS handshake, for `https`) has not finished within this time, the fetch rejects with a message like `std/network: request timed out after 300 ms`.
- **Default:** `0`, meaning **no deadline**. A silent host can keep this fetch waiting forever—and an unanswered fetch keeps your whole program alive. That is correct for a program that must wait, but dangerous for one that merely *hopes*.
- **Guidance:** give every fetch that has a natural "too long" a timeout. Interactive tools: a few seconds. Background sync: tens of seconds. The [errors page](./05-errors-and-timeouts.md) shows the `try`/`catch` shape.
- **Interaction with signals:** if you also pass a `signal` from `AbortSignal.timeout(ms)`, fetch uses whichever deadline is sooner. You do not need both; pick one spelling. This page recommends `timeout` for simple cases and signals (page 5) when you need to cancel from elsewhere.

### `signal` — the remote cancel button

- **What it is:** an `AbortSignal` (page 5 explains the whole family). Passing one means "someone else may cancel this request": an `AbortController` you hold, a timeout signal, or a combined `AbortSignal.any([...])`.
- **Default:** a signal that never aborts.
- **Notes:** an already-aborted signal rejects the fetch *before any network traffic*. Aborting mid-request ends the request; aborting mid-body errors the body stream after the response was already delivered.

### `redirect` — what to do with "go elsewhere"

Servers often answer "not here, try *there*" with a 301/302/303/307/308 status and a `Location` header. Three spellings:

- `"follow"` (**default**) — go to the new address and bring back *that* answer. Up to 20 hops; a 21st rejects with `std/network: too many redirects`. Two rewriting rules apply: a followed **303** always becomes a GET with no body (except HEAD stays HEAD), and a followed **301/302 after a POST** becomes a GET with the body dropped (content headers removed too). A **307/308** keeps method and body exactly. Crossing to a different origin (different host/port/scheme) also drops your `authorization` and `cookie` headers — your badge should not be shown to a stranger.
- `"manual"` — do not follow; hand you the redirect response itself (status 302, readable `Location` header via `response.headers`). Choose this when *you* want to see and judge each hop.
- `"error"` — treat any redirect as a request failure; the fetch rejects. Choose this for APIs whose contract says "a redirect here is a bug."

Common pitfall: with the default follow, a POST that half the internet expects to stay a POST may arrive as a GET at the destination, because of the 301/302 rule above. If your POST must survive, the server should answer 307/308, or you use `"manual"` and handle it yourself.

### `duplex` — required companion for streaming bodies

- **What it is:** the string `"half"`, meaning "this request sends and receives at the same time" (in web-platform terms, full-duplex streaming). CP3's spelling: only `"half"` is meaningful.
- **When:** required exactly when `body` is a stream (kind 6 above). Fetch rejects a streaming body without it, with the message `std/network: streaming request body requires duplex: "half"`. For every other body kind, omit it.
- **Why it exists:** a streaming upload means fetch cannot know the total length in advance, so it must speak chunked transfer — a materially different mode of the request. The flag is the compiler/runtime asking you to say that out loud, so the choice is never accidental.

### `headers` — pinned notes (already covered above)

A `Map<string, string>` or a `Headers` object. One `Name: value` line each, except the four fetch-owned names. Repeated entries in a `Headers` object are preserved in order when flattened.

### `tls` — per-request trust tweaks (https only)

An object with three optional fields, used only when the URL is `https://`:

- `rejectUnauthorized` (boolean, default `true`) — verify the server's certificate chain and name. Setting `false` also turns off the identity check. This is a loaded risk: it exists for private-CA tests, and it silently accepts any certificate, including an attacker's. Default stays on; leave it on unless you truly mean it.
- `servername` (string) — the name sent in the TLS handshake (SNI) and checked against the certificate, overriding the URL host. For reaching a named site by numeric address.
- `ca` (string) — extra trust anchors: a PEM bundle file path **or** inline PEM text. Use it for a private/corporate CA that the built-in Mozilla bundle does not know. (The built-in bundle, the `SSL_CERT_FILE` environment override, and the TLS 1.2 floor are explained in the [TLS section](../03-transport/03-tls/index.md).)

### Stored-only fields: `mode`, `credentials`, `cache`, `referrer`, `integrity`, `keepalive`

For completeness, because web fetch documentation loves these names: CP3 *accepts and stores* all six (on the options and on a `Request` object, where `fetch(request)` carries them over), but the transport does not act on them today. No request line, header, or connection behavior changes because you set them. They are spelled here so that code ported from web examples compiles and round-requests — not because they do anything yet. Do not build security decisions on `credentials` or `cache` in CP3; they are labels without machinery behind them.

## Request construction and owned headers

Recall from the [section index](./index.md) that fetch owns the request head. Concretely, in order:

1. Request line: method, target (path plus query), `HTTP/1.1`.
2. `Host:` line, `Accept: */*`, `Connection: close`.
3. Your headers (minus the four owned names).
4. `Accept-Encoding: gzip, deflate, br` — unless you supplied your own, which is then sent verbatim and *disables* fetch's packed-answer handling expectations on your side of the contract (fetch still unpacks what arrives; it just stops advertising).
5. Framing: `Content-Length` for a known body, or `Transfer-Encoding: chunked` for a streaming one.
6. Blank line, then the body bytes (non-streaming).

If you are debugging with a server that logs raw requests, this is the exact body you sent.

## Options from a variable

The options do not have to be an inline literal. An options *object in a binding* (a plain record with the same field names) is read field by field at the use site, exactly like the literal. This powers the classic pattern:

```ts
const init = { method: "POST", body: "hello" };
const response = await fetch(url, init);
```

One caveat: the runtime reads the fields from the shape it can see. A computed, dynamically-assembled object that the compiler cannot resolve to a known shape is a type error at the use site ("the fetch options must be an object literal (a RequestInit)"). Build the object plainly, in code the compiler can read.

## Common pitfalls

1. **Headers as an object literal.** Type error, on purpose. Build a `Map<string, string>` (or a `Headers` object).
2. **Setting `host`/`content-length` yourself.** Skipped silently by design; fetch owns them.
3. **No `duplex: "half"` with a stream body.** Immediate rejection, by design.
4. **Trusting `credentials`/`cache` to do something.** Stored only, today.
5. **Forgetting method when sending a body.** Default GET plus a body is a body nobody reads. POST is the usual intent.
6. **No timeout on a fetch that must finish.** `timeout: 0` (the default) waits forever. Say the deadline out loud.

## Next step

[Reading the response](./03-reading-the-response.md) — every way to read the body, and the one-reader rule.
