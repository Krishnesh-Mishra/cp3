---
title: "Sending a response"
---
## Definition

Sending is choosing three things: a **status** (how it went), a **kind of body** (text? JSON? raw bytes?), and the **body itself**. CP3's `res` methods bundle those choices into friendly calls. This page teaches each sending method by what it puts on the wire — status, content type, body — because those three facts are the whole contract.

Remember the section rule: preparation (`status`, `header`, cookie helpers) chains freely and sends nothing; the first **terminal** method below actually sends the answer and ends the request.

## `res.status(code)` — prepare the summary number (chainable)

```ts
res.status(201).text("created");
```

`status(code)` sets the status number and returns `res` so calls chain. Default status is 200. Codes you will use daily: 200 OK, 201 Created, 204 No Content, 301/302/307/308 redirects, 400 Bad Request, 401/403 auth refusals, 404 Not Found, 413 Payload Too Large (body limits), 500 Internal Server Error.

Common pitfall: calling `status` *after* a terminal send does nothing (the answer already left). Set it before, in the chain.

## `res.text(data, status?)` — the plain-body answer

```ts
res.text("ok");
res.text("made", 201);
```

Sends `data` as the body with status 200 (or your second argument). Content type is text-flavored (`text/plain`-family handling in the runtime). This is the default answer shape — health checks, simple messages, error strings.

## `res.json(payload, status?)` — the JSON answer

```ts
res.json({ ok: true });
res.json(7);                       // body: 7
res.json("hi");                    // body: "hi"
res.json(true);                    // body: true
res.json({ error: "nope" }, 400);  // status rides along
res.json();                        // empty-body form (buffered/empty semantics)
```

- **Object/array payloads** are serialized to JSON text for you and answered as `application/json`.
- **Scalar payloads** (`number`, `string`, `boolean`) serialize as their JSON spelling.
- The optional second argument is the status.
- This mirrors the [JSON chapter](/standard-library/09-json/): values that are not part of the JSON data model follow the serializer's rules — build plain data (objects, arrays, scalars) for answers.

## `res.send(payload?)` — the dispatching answer (read carefully)

`send` looks at what you hand it and picks a body kind:

| You pass | Status | Content type | Body |
| --- | --- | --- | --- |
| nothing / no payload | whatever `status()` set (default 200) | (buffered semantics) | whatever was buffered, else empty |
| a string | set-or-200 | `text/html` | the string |
| a Buffer | set-or-200 | `application/octet-stream` | the raw bytes |
| an object or array | set-or-200 | `application/json` | its JSON text |
| another scalar (bool, …) | set-or-200 | `application/json` | its JSON spelling |
| a **number** | **the number itself** | — | **empty** |

The last row is CP3's pinned meaning and differs from the web framework it otherwise mirrors (there, `res.send(200)` bodies the text `OK`; here it sends status 200 with an empty body — the test suites pin the empty form). In other words: `res.send(203)` is a status-only answer, a deliberate idiom. If you want the *number* as a JSON body, write `res.json(203)`.

```ts
app.get("/str", (req, res) => { res.send("<b>hi</b>"); });      // text/html
app.get("/obj", (req, res) => { res.send({ ok: true }); });    // JSON
app.get("/num", (req, res) => { res.send(203); });             // 203, empty
app.get("/empty", (req, res) => { res.send(); });              // buffered/empty
```

## `res.sendStatus(code)` — status with its phrase as the body

```ts
res.sendStatus(404); // status 404, body "Not Found"
```

Sends the code, with the standard reason phrase as a `text/plain` body. Handy for terse refusals. (Contrast: `res.send(404)` is status 404 with an *empty* body.)

## `res.jsonp(payload, status?)` — JSON with an optional callback wrapper

```ts
res.jsonp({ ok: true });
// with ?callback=fn in the query:  body is  fn({...});  as text/javascript
// without it:                     plain JSON, like res.json
```

A legacy browser pattern: if the visitor's query carries `callback`, the JSON is wrapped as a function call the page can execute; otherwise it behaves exactly like `res.json`. The status argument works as on `json`.

## `res.redirect(url, status?)` — "go elsewhere"

```ts
res.redirect("/new");       // 302 + Location: /new
res.redirect("/new", 301);  // permanent
res.redirect("/new", 307);  // method- and body-preserving (fetch page 2 explains)
```

Terminal: sets the `Location` header and sends an (essentially empty) body with the status (302 by default). Relative URLs work — resolution is the client's job, exactly like real HTTP. This is the server half of the redirect stories in [fetch options](../../01-fetch/02-request-options.md).

## What the chain really does

`status` and `header` (next page) only *record* values into the pending answer. Terminal methods flush the recorded head (status line + headers) plus their body, mark the response sent, and stop the dispatcher walk. That is why ordering mistakes are silent (a late `status()` is simply never read) rather than loud — and why the discipline "prepare, then send once" prevents a whole class of mysteries.

## `res.statusMessage`

```ts
res.status(418);
res.statusMessage = "short and stout";
res.text("teapot body");
```

`res.statusMessage` is a writable string: when set (non-empty), it replaces the default reason phrase on the status line (`HTTP/1.1 418 short and stout`). Empty means the default phrase. It affects only the cosmetic phrase — status-code logic everywhere keys off the number. (Used by the test suites to pin custom reason lines.)

## Common pitfalls

1. **Expecting `res.send(200)` to body `OK`.** CP3: status 200, empty body. Use `sendStatus(200)` for phrase-as-body, `json(200)` for a JSON number.
2. **Status after send.** Dead call. Chain preparation first.
3. **Two terminal calls in one handler.** First wins; delete the second.
4. **`res.json` with non-JSON-model values** (functions, class instances with behavior). Build plain data.
5. **Forgetting that `send(string)` is `text/html`.** For plain text, prefer `text(...)` so browsers do not render your message as a page.

## Next step

[Headers and helper methods](./02-headers-and-helper-methods.md) — header and helper methods.
