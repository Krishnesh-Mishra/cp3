---
title: "Body limit"
---
## Definition

Your server dispatches handlers at headers time while the body streams in (request section), accumulating it in memory. That has a shadow: a visitor can send a 2-gigabyte "body" and your process will dutifully hold it unless someone says no mid-upload.

The **body limit** is a size gate enforced **during accumulation**: "bodies over N bytes are refused with 413 the moment the running total crosses N, and your handler never completes a read." One number, one early refusal, a whole class of accidents prevented. The gate registers when the middleware runs at headers time; each arriving chunk is checked before it is appended.

## The two spellings

```ts
// Config form (installed first at construction):
const app = createServer({ bodyLimit: 1048576 });   // 1 MiB, as a byte count

// Middleware form (position is yours):
app.use(bodyLimit(1048576));
```

Both build the same gate. Behavior, precisely:

- The running buffered size is compared against your limit as each chunk arrives.
- **Over the limit:** the request is refused terminally — status **413** — and the handler never completes a body read (a handler awaiting `req.text()` sees the read fail after the refusal is already on the wire). A `req.body` stream subscriber sees an `"error"` event instead. The refusal happens *before parsing and before any handler body work*, and the accumulated buffer stops growing at the crossing chunk.
- **At or under:** the request proceeds (`next()`), untouched.
- The parsers' own `limit` options register the same accumulation gate (the tightest registered limit wins), so a parser refuses mid-upload too, with its `request entity too large` wording.

## The limit value: a plain byte count (read this before assuming strings)

- **Spelling:** a number — bytes. `bodyLimit(16)` refuses anything over 16 bytes (the test fixture's teaching example). `bodyLimit: 64` in config likewise.
- **No size strings here:** unlike compression's `threshold: "1kb"` and the body parsers' `limit: "1mb"`, the landed `bodyLimit` gate takes numbers only. `bodyLimit("1mb")` does not parse a unit — write bytes (`1 << 20` is a fine CP3 idiom), or use a parser's own `limit` string where that is the gate you meant (body-parsing section).
- **Edge values, honestly:**
  - `bodyLimit(0)` refuses every non-empty body (any positive size exceeds 0). Empty-body requests pass.
  - A **negative** limit disables the gate entirely (the check is guarded by "limit ≥ 0"). Disable sentinels need no special spelling beyond a negative number; omitting the option is clearer.
  - Fractional numbers compare as-is against the integer byte size (effectively "over 16.5 bytes" ≡ over 16 bytes, since sizes are whole). Spell whole numbers anyway.

## Ordering: why this helper stands early

In the config form, installation order is **body limit → CORS → static** — the size gate is literally first in the line, before preflights and files. As a middleware you control, put it first among your body-touching helpers:

```ts
app.use(bodyLimit(1 << 20));   // 1. refuse oversize letters
app.use(json());               // 2. parse what remains (its own limits apply too)
app.post("/items", handler);   // 3. handle
```

Ordering consequences worth knowing:

- A limit-413 never reaches parsers or handlers (no wasted parse work, no partial handler side effects).
- The parsers (`json()` etc.) carry **their own** limits with their own refusal wording (413 `request entity too large` from the parser layer — body-parsing section). Global gate and parser gate compose: the earlier refusal wins. Set `bodyLimit` as your firm ceiling and parser limits as per-endpoint refinements, or set only one gate — decide once per app, on purpose.
- The compression helper is *response*-side; it neither needs nor respects this gate. Uploads are plain on the wire regardless.

## Choosing your number

- **Measure your real payloads first.** Log/inspect typical and p95 sizes of your largest legitimate body (usually a JSON post or a form upload), then set the limit comfortably above (2–5× headroom), not at the average.
- **Upload endpoints differ.** A file-upload route may legitimately need 50 MiB while the JSON API needs 100 KiB. The global gate is one number; use parser limits or a mounted limit for the exception: `app.use("/upload", bodyLimit(50 << 20))` before its handler... and keep the global ceiling honest for everything else.
- **413 is a client fault, answer like one.** The built-in refusal body is deliberately terse (`request entity too large` from the accumulation gate — the same wording as the parsers'), and the gate answers *itself* terminally — it never reaches `onError`. If your API wants a structured refusal body (say, JSON), write the gate yourself as an early middleware: await the body, compare its length, and answer your own 413 before calling `next()`. (The body-parsing section explains the same direct-answer behavior for parser refusals.)

## What the gate cannot do

The gate refuses as soon as the accumulated size crosses the limit — including mid-stream — but it does not stream-refuse a slow-loris-style trickle under the limit (that is connection-layer territory: the transport section's timeouts), and it does not decompress or discount packed uploads (there is no request decompression in the buffered path). Treat `bodyLimit` as the steady-state memory guard it is, paired with request timeouts where connection abuse is in scope.

## Common pitfalls

1. **Writing `bodyLimit("1mb")`.** Numbers only here; bytes (`1 << 20`).
2. **Setting the limit at the average payload.** First big-but-legitimate upload dies. Headroom, measured.
3. **Forgetting the gate exists when debugging a parser 413.** Two gates can refuse (the global `bodyLimit` and a parser's own `limit`); the tightest registered limit fires first. Check position order to see which fired.
4. **Expecting the limit to stop a handler mid-work.** It runs before handlers, period.
5. **Mounting the limit after the parser.** The parser's own limit (or worse, its parse work) happens first. Gate early.

## Next step

[Writing your own middleware](./05-writing-your-own-middleware.md) — building line helpers of your own.
