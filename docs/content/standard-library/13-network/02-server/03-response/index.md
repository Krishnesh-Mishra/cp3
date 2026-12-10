---
title: "Response"
---
## Definition

`res` is your voice. Your handler holds it, and the first time you *send* something through it, the visitor gets your answer and the request's story ends.

Three kinds of things `res` does:

1. **Prepares** (chainable, sends nothing yet): `res.status(201)`, `res.header("x-step", "1")`, `res.cookie(...)`. These prepare the response head.
2. **Sends** (terminal — the first one wins): `res.text(...)`, `res.json(...)`, `res.send(...)`, `res.redirect(...)`, `res.sendFile(...)`, `res.render(...)`.
3. **Streams** (piece by piece): `res.write(...)` pieces, `res.flush()` pushes, `res.end()` closes.

In other words: prepare the response head, then either send one body (terminal) or stream it in pieces. Once anything is sent, later preparation/sending does not start a second answer — the first terminal write wins, and `res.sent()` (internal state the dispatcher checks) is how the server knows the request is done.

## Contents of this sub-section

1. [Sending a response](./01-sending-a-response.md) — status, `text`, `json`, the many faces of `send`, `sendStatus`, `jsonp`, `redirect`
2. [Headers and helper methods](./02-headers-and-helper-methods.md) — `set`/`append`/`get`, `cookie`, `type`, `vary`, `location`, `links`, `attach`, `download`, `format`, `statusMessage`, `headersSent`
3. [Streaming, flush, and files](./03-streaming-flush-and-files.md) — `write`/`flush`/`end`, `sendFile`, and how compression hooks in

(Cookies get their own section next door: [../05-cookies](../05-cookies/index.md) — this section covers the `res.cookie` call shape; that section covers the whole cookie story.)

## The one rule to note: first terminal write wins

```ts
app.get("/once", (req, res) => {
  res.text("first");
  res.text("second");   // ignored: a response is already on its way
});
```

A common pattern is to set a status after sending, or "reply then also redirect," and are baffled when only the first lands. Prepare first (status/headers/cookies chain freely), send once. If you find yourself writing two terminal calls in one handler, one of them is dead code — delete it at writing time, not at debugging time.
