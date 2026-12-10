---
title: "Fetch with a Request object"
---
## Definition

So far the question and the sending were one breath: `fetch(url, options)`. A **Request object** separates the two: first you *write the body* and keep it in a named object, then you *send that body* with a plain `fetch(request)`.

Why bother? Three honest reasons:

1. **Reuse.** The same body sent twice (a retry, a mirrored call) is one object used twice — no re-typing the options.
2. **Shape.** A function can build and return a Request, and another function can send it. The body becomes a value you can pass around, log, and inspect before it is sent.
3. **Reading it back.** A Request's own body can be read locally (`await req.text()`) — useful for debugging "what exactly am I about to send?"

In other words: `fetch(url, init)` *writes and posts in one step*; `new Request(url, init)` writes, and `fetch(request)` posts.

## Writing the body

```ts
import { Request, fetch } from "std/network";

const request = new Request("https://example.com/echo", {
  method: "POST",
  body: "hello-body",
});

console.log(request.method);          // "POST"
console.log(request.url);             // the address
console.log(await request.text());    // "hello-body" — reading your own letter

const response = await fetch(request);
console.log(response.status);
```

Field by field, the Request mirrors the fetch options from the previous page:

- `request.url` — the destination address (the constructor's first argument).
- `request.method` — the verb, default `"GET"`.
- `request.headers` — a Fetch **Headers** object holding your pinned notes. (Note the difference from the server side, where request headers are a Map. On the fetch side — both here and in `fetch(url, {headers})` — you may pass either a Map or a Headers object; the Request always stores a Headers object.)
- `request.body` / `request.hasBody` — the body's bytes as a string, and whether a body was given at all. Body kinds from page 2 apply here too: a `Buffer` body stores its bytes, a `Blob`/`File` body stores its raw bytes, a `FormData` body is kept as the form (see below).
- `request.signal` — the cancel button carried with the body (page 5).
- The stored-only labels (`mode`, `credentials`, `cache`, `redirect`, `referrer`, `integrity`, `keepalive`) ride along exactly as on the options page — accepted and carried into `fetch(request)`, with `redirect` the one that acts (page 2). If `redirect` was left empty on the Request, `fetch(request)` treats it as `"follow"`.

**The one-reader rule applies here too.** A Request's body can be read once: the first local reader wins, `request.bodyUsed` flips to `true`, and a second local read rejects. `request.clone()` makes an independent copy with its own unread body and its bodyUsed flag reset — the standard way to send the same body twice after reading it once locally:

```ts
const request = new Request(url, { method: "POST", body: "hello-body" });
const copy = request.clone();
console.log(await copy.text());    // read the copy…
console.log(await request.text()); // …and the original, each once
```

The Request also offers the same reader family as a response: `text()`, `arrayBuffer()`, `bytes()`, `blob()`, `formData()`, `json<T>()`, and a streaming handle via `bodyStream()` (the language-level `request.body` stream spelling lowers to it; the `request.body` *field* you saw above is the bytes).

## Sending it

`fetch(request)` drives the identical transport as `fetch(url, init)`: same head ownership, same redirect rules, same unpacking, same timeout/abort behavior. The Request's stored fields become the effective options. There is no second, lesser code path — a body is a body.

## FormData: the multi-part body

`FormData` is the object for form-shaped sends: named fields, some text, some files, all in one multipart body. Think of a paper form with labeled boxes, where one box can hold an attached file.

```ts
import console from "std/console";
import { fetch, FormData } from "std/network";
import { Buffer, File } from "std/data";

const form = new FormData();
form.append("note", "textpart");
form.append("raw", Buffer.from("bufpart"));
form.append("doc", new File(["file-content-123"], "hello.txt", { type: "text/plain" }));

const response = await fetch("https://example.com/up", {
  method: "POST",
  body: form,
});
```

How to read this:

- `form.append(name, value)` adds one field. Values may be strings, Buffers, Blobs, or Files; a File/Blob append may take a third filename argument.
- You **do not** set the `Content-Type` yourself. When fetch sees a FormData body, it encodes the multipart text with a boundary it chooses and pins `Content-Type: multipart/form-data; boundary=...` for you (unless you already set a content-type header). Hand-setting a boundary is a classic way to corrupt a form post; fetch refusing to let you is kindness.
- Field access mirrors the response side: `form.get(name)` (the field's value — text, `Blob`, or `File` — or `undefined` when missing), `form.getAll(name)`, `form.has(name)`, `form.set(name, value)` (replace), `form.delete(name)` (the delete operation), `form.keys()`, `form.values()`, `form.forEach((name, value) => ...)`, iterating in insertion order.

The same form can ride in a Request object: `new Request(url, { method: "POST", body: form })` keeps the form attached, and `fetch(request)` encodes it identically.

## The constructible Response (for fallbacks and tests)

`Response` is the fetch-family class for *building* a response value yourself — the way `Request` builds a question, `Response` builds an answer. `fetch` never returns this exact class (it returns the live transport response), but the reader surface is the same, which makes Response perfect for fallbacks and unit-test doubles:

```ts
import { Response } from "std/network";

const made = new Response("plain body", { status: 201 });
console.log(made.status);          // 201
console.log(made.ok);              // true (200-299)
console.log(await made.text());    // "plain body"
```

Constructor forms: `new Response(bodyText)` (status 200), `new Response(bodyText, { status: 201, headers: ... })` where `headers` accepts a Headers object or a Map. Fields mirror the fetch response: `ok`, `status`, `statusText`, `headers`, `url`, `redirected`, `type` (here `"default"`), plus the streaming `body` handle and the same readers.

Three static builders cover the common shapes:

- `Response.json(value, ...)` — a JSON answer. The value is serialized for you. Read the results back locally:

```ts
const r = Response.json({ ok: true });
console.log(r.status);        // 200
console.log(await r.text());  // the JSON text
```

With a status: `Response.json({ n: 1 }, { status: 201 })` — the second argument is an options object carrying `status` (and optionally `headers`).

- `Response.error()` — the canonical failure value: status `0`, `ok` false, `type` `"error"`, empty body. Use it as a fetch stand-in that reads as an error everywhere a real failed fetch would.
- `Response.redirect(url, status?)` — a redirect answer (302 by default): `Response.redirect("https://example.com/target")` and `Response.redirect(url, 301)` both work. Its `status` tells you which you built.

## Request readers and the local body

A Request is unusual: you can read its body *without sending it anywhere*. That powers a debugging pattern worth learning early:

```ts
const request = new Request(url, { method: "POST", body: jsonText });
console.log("about to send: " + (await request.clone().text()));
const response = await fetch(request);
```

The `clone()` is load-bearing: reading the original first would mark it used and the send itself... still works (sending reads the stored bytes through the transport, not through your local reader), but the honest, safe habit is clone-then-read, so your local inspection never interferes with the body.

## Two body fields, one name

Careful readers notice `request.body` appears twice in spirit: as the stored **bytes field** (`request.body`, a string) and as the **stream handle** (`request.bodyStream()`, the language-level streaming spelling). The field is the bytes you set; the stream is a live handle over those same in-memory bytes, for feeding piece-by-piece into another fetch upload. They are views of one body, not two bodies — reading via the stream claims the body just like any other reader.

## Common pitfalls

1. **Reading a Request, then being surprised by `bodyUsed`.** One local read per Request (or per clone).
2. **Setting multipart Content-Type by hand.** Let fetch own the boundary.
3. **Confusing `Response` (built) with the fetch result (live).** Same readers, different origins. A built Response never touches the network.
4. **Fetching a Request you already consumed via a stream.** Clone first.
5. **Expecting stored-only labels to act.** `redirect` acts; the rest ride along (page 2).

## Next step

[Errors and timeouts](./05-errors-and-timeouts.md) — the rejection shapes, `AbortSignal`/`AbortController`, and how deadlines compose.
