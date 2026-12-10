---
title: "Reading the response"
---
## Definition

The response arrives in pieces, like a body being slid under the door page by page. You have two kinds of choices for opening it:

1. **Wait for the whole body, then read it in one format.** The reader methods (`text()`, `json()`, `arrayBuffer()`, ...) do this: each waits until the last piece arrives, then hands you the complete content in the format you asked for. Simple, and right for almost everything.
2. **Watch the pages slide in as they arrive.** The streaming form (`response.body`) hands you each piece the moment it lands. Right for huge downloads and live feeds, where waiting for the whole body would mean waiting forever.

There is exactly **one catch**, and it shapes this whole page: **a body can be read only once.** One reader claims the body; after that, the body is used up. This is not CP3 being picky — it mirrors the physics of a stream. You cannot un-slide pages under the door. The escape hatch is `clone()`, covered below.

## The reader methods, one by one

Every reader is `await`ed and returns a promise. Every reader waits for the complete body (or rejects if the request dies first).

### `await response.text()` — the body as a string

```ts
const text = await response.text();
```

The default choice. Use it when the answer is text-shaped: HTML, plain text, JSON text you will parse yourself, log output. If the body is not valid UTF-8 text, you still get *a* string (the bytes as they are); text() does not validate your meaning, it just decodes.

### `await response.json<T>()` — the body parsed as JSON, checked against T

```ts
interface User {
  id: number;
  name: string;
}

const response = await fetch(url);
if (response.ok) {
  const user = await response.json<User>();
  console.log(user.name);
}
```

- `T` is **required**. Bare `response.json()` is a compile error in CP3 — the same rule as `JSON.parse` in the [JSON chapter](/standard-library/09-json/). The promise resolves to a value already validated against `T`'s shape at runtime; a shape mismatch rejects.
- `T` may be `string`, `number`, or `boolean` for a body that is a bare JSON scalar (`"hello"`, `42`, `true` in the body text), or a reified interface shape (declared with `interface`) for objects, validated field by field.
- Common pitfall: asking for `json<User>()` from a body that turns out to be an error page. The parse fails and the promise rejects. That is why the `response.ok` check above comes first: an error page is HTML text, not your User shape.

### `await response.arrayBuffer()` and `await response.bytes()` — the body as raw bytes

```ts
import { Buffer } from "std/data";

const bytes: Buffer = await response.arrayBuffer();
console.log(bytes.length);
```

Both names handing you the same thing: a `std/data` **Buffer** holding the exact bytes. `bytes()` is the web-platform spelling; `arrayBuffer()` is the older spelling. Pick one; they are twins. Use bytes whenever the content is not text: images, archives, binary protocols. A Buffer's `.length` is its byte count, and `bytes.toString("hex")` renders bytes as hex (the test suites use this to pin exact bytes).

### `await response.blob()` — the body as a typed chunk of bytes

```ts
const blob = await response.blob();
console.log(blob.size);   // byte count
console.log(blob.type);   // the Content-Type header value, or "" if none
const text = await blob.text();
```

A **Blob** is a pile of bytes with a content-type label attached. `blob()` labels the pile from the response's `Content-Type` header: here `text/plain`, so `blob.type` is `"text/plain"`. Reach for Blob when you want to keep the bytes *and* their declared kind together — feeding a file maker, an uploader, or another fetch body (page 2 of this section).

### `await response.formData()` — the body as named form fields

```ts
const form = await response.formData();
const name = form.get("name");
```

Parses a `multipart/form-data` or `application/x-www-form-urlencoded` body into a `FormData` object: named fields you query with `form.get(name)` (`undefined` when missing), `form.has(name)`, `form.getAll(name)` for repeated fields, and so on. This is the receiving twin of the `FormData` body you can send (next page). Reach for it when a form post comes back at you — your own server's upload endpoint, for example.

### `response.body` — the streaming handle

```ts
const response = await fetch(streamUrl);
response.body.on("data", (chunk) => {
  console.log("piece: " + chunk);
});
response.body.on("end", () => {
  console.log("all pieces arrived");
});
response.body.on("error", (err) => {
  console.log("the stream broke");
});
```

- `response.body` (also spelled `response.bodyStream()` in the runtime) is the live handle. Subscribe with `on("data", cb)` for each piece, `on("end", cb)` for completion, `on("error", cb)` for mid-stream failure.
- Pieces arrive in order, as they arrive. A text-shaped handler parameter receives string pieces (`chunk` above is a string); a `Buffer`-shaped parameter receives Buffer pieces — the same conversion rule WebSocket messages use.
- `response.body.cancel()` stops the transfer deliberately.
- Streaming claims the body too: once you subscribe, the buffered readers are no longer available (one-reader rule), and vice versa.

When is streaming the right tool? When the body is very large (you process pieces without holding the whole thing), when it never ends (a live feed: server-sent events, a tailing log), or when the first piece matters *now* and the rest can follow. The test suite pins this exactly: a server writes three timed chunks with pauses; the client's `body` handler prints them one, two, three as they land.

## The one-reader rule, and `bodyUsed`

```ts
const response = await fetch(url);
const first = await response.text();
const second = await response.text(); // rejects: body already used
```

The second call rejects with `TypeError: Body is unusable: body already used`. And `response.bodyUsed` tells you beforehand: `false` until a reader or the stream claims the body, `true` after. Check it when code paths differ ("have I already read this?") instead of discovering the rejection.

## `clone()` — two copies before reading

```ts
const response = await fetch(url);
const copy = response.clone();          // independent copy, own unread body
const text = await response.text();      // read the original…
const bytes = await copy.arrayBuffer();  // …and the copy, each once
```

`clone()` must be called *before* anyone reads. Each clone gets its own unread body state, fed by the same arriving pieces. This is the standard trick for "I need the text for logging *and* the JSON for parsing": clone first, then read each copy once, in different formats.

Common pitfall: cloning *after* reading. The body is used; there is nothing left to copy.

## The Headers object

`response.headers` is a Fetch **Headers** object, not a Map. It is case-insensitive (names match regardless of body case) and duplicate-aware. The surface, in plain words:

- `headers.get(name)` — the value, or `""` when absent. (Duplicates combine.)
- `headers.has(name)` — yes/no.
- `headers.set(name, value)` — replace, on a Headers object you built yourself.
- `headers.append(name, value)` — add another entry (duplicates kept).
- `headers.delete(name)` — remove (spelled `delete` in CP3 source; the runtime member is the delete operation).
- `headers.entries()` — every `[name, value]` pair, in order, duplicates kept. Right for iterating over all headers.
- `headers.keys()` / `headers.values()` — names or values in first-seen order, duplicates combined.
- `headers.forEach((value, name, headers) => ...)` — visit each entry in order.
- `headers.getSetCookie()` — every `Set-Cookie` value, uncombined, one array element per cookie. Essential for exact cookie handling; `get("set-cookie")` would mash them together.

You can also construct one: `new Headers()` and `new Headers(map)` (from a `Map<string, string>`) both work, and fetch accepts a Headers object in its `headers` option, flattening it to lines.

## Which promise rejects when

A reader rejection means the *body* failed, even though `fetch` itself already resolved happily:

- The connection dropped mid-body.
- A packed (gzipped/deflated/Brotli) body was corrupt or truncated — unpacking fails partway.
- A `json<T>()` body did not match `T`'s shape, or was not JSON at all.
- You aborted mid-body (next pages): the buffered readers reject, and a subscribed stream gets its `"error"` event instead.

That is why reader calls belong inside the same `try`/`catch` discipline as the fetch itself, especially for `json()`:

```ts
try {
  const response = await fetch(url);
  if (!response.ok) throw new Error("status " + response.status);
  const user = await response.json<User>();
  console.log(user.name);
} catch (e) {
  console.log("could not get a user: " + e);
}
```

## Clone sinks and redirect draining

Two machinery details explain odd corners you might meet:

1. **Redirect hops are drained, not delivered.** While fetch follows a redirect chain, the intermediate bodies are read and discarded by the transport; only the final hop's body state reaches you. That is why a `"manual"` redirect response still has a readable (empty-ish) body: it was delivered as a final response, so its state is yours.
2. **Clones are fed by sink fan-out.** The body state keeps a list of clone sinks; every decoded segment is appended to each live sink. Cloning late in a stream therefore still receives everything from the start — the state buffers, it does not merely tee the live tail. (Cloning *after a read claimed* the body is still rejected; buffering helps clones, not second readers.)

## Common pitfalls

1. **Reading twice.** One body, one reader. Clone first if you need two formats.
2. **`json()` without `<T>`.** Compile error, on purpose. Name the shape.
3. **Assuming the body is present when fetch resolves.** Only the head is. Readers wait; let them.
4. **Printing a reader call without `await`.** You printed a promise.
5. **Using `headers.get` for cookies.** Multiple cookies combine/mangle. Use `getSetCookie()`.
6. **Subscribing to `body` and also calling `text()`.** The stream claims the body; the reader then rejects. Pick one mode.

## Next step

[Fetch with a Request object](./04-fetch-with-a-request-object.md) — building the body first, then sending it; plus `FormData` and the constructible `Response`.
