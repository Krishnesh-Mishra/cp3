---
title: "Compression"
---
## 1. Definition: transmitting a compressed body

**Compression** is the encoding of a body in a more compact form for transmission. Compressible encoders replace repeated byte sequences with short references to earlier occurrences. The server compresses the response body before sending; the client (a browser, or CP3's `fetch`) decompresses it on arrival and exposes the original bytes to application code.

The benefit is proportional to body redundancy. HTML, JSON, JavaScript, CSS, and SVG are highly repetitive: a response that compresses to one third of its original size traverses a slow connection in correspondingly less time and consumes correspondingly less bandwidth.

### Negotiation

Compression is never applied unilaterally. Two steps are required:

1. **The client advertises support.** Every modern browser (and CP3 `fetch`) sends an `Accept-Encoding` header on each request naming the codings it can decode — for example, Brotli (advertised as `br`), gzip, and deflate.
2. **The server selects a coding.** The server reads that header, selects the best coding the client advertised, compresses with that coding, and marks the response with a `Content-Encoding` header (for example `Content-Encoding: br`) identifying the coding used.

If the client sends no such header, the server either selects a coding by default or sends the body uncompressed; section 11 (`enforceEncoding`) governs that case.

In summary: the client advertises the codings it can decode, the server encodes with one of them, and the client decodes. Application code on either side never observes compressed bytes.

### When not to compress

Compression exchanges computation for transferred size. It is counterproductive in three common situations, all of which CP3's defaults respect (mechanisms in section 12):

1. **Already-compressed content.** JPEG images, ZIP archives, and MP4 video are already compressed by their respective formats. Compressing them again expends CPU for a negligible reduction (occasionally an increase, due to wrapper bytes). The default filter therefore compresses only text-like content types.
2. **Small bodies.** Compressing a 40-byte response costs more in headers and encoder setup than it saves. The `threshold` option (section 5) excludes small known bodies; the default is 1 KiB.
3. **Latency-sensitive streams.** Compression buffers data into encoder chunks. `res.flush()` (response section) forces pending compressed output to be sent immediately, but compressing a slow trickle of data is wasteful. Slow streams are ordinarily latency-critical rather than size-critical.

Accordingly, enabling compression does not shrink every response. HTML, JSON, JavaScript, and CSS responses typically shrink substantially; images and archives remain unchanged, correctly; small responses remain uncompressed, correctly.

## 2. Minimal example

```ts
import console from "std/console";
import { createServer, compression } from "std/network";

const app = createServer();

// Compression middleware must be registered before the routes that send large bodies.
app.use(compression({ threshold: "1kb", level: 1 }));

app.get("/", (req, res) => {
  res.text("A response worth compressing.\n".repeat(80));
});

app.listen(48237, () => {
  console.log("listening");
});
```

Check it from a terminal:

```text
curl --compressed -i http://localhost:48237/
```

- `--compressed` tells curl: "ask for packing, and unpack for me."
- `-i` shows the reply headers. Look for the packing stamp: `Content-Encoding: br` (or `gzip`), plus `Vary: Accept-Encoding`.

From CP3 itself, no special handling is needed — unpacking is built into `fetch` (all three packings). The test suites prove both halves: a CP3 server packs, a CP3 `fetch` unpacks, and the reader sees the original text.

Two things to notice in the quick start:

- `app.use(compression(...))` is registered **before** the route that sends. Registration order is walk order (middleware index): a compression middleware installed after an answering route never sees that request's answer.
- The options object is an object literal. Every key is optional; omitted keys keep the defaults this page documents one by one.

## 3. How the choice is made: negotiation, step by step

"**Negotiation**" sounds grand; it is just this five-step conversation, run fresh for every response:

### Step 1: read the asking note

The server reads the request's `Accept-Encoding` header — the visitor's list, e.g.:

```text
Accept-Encoding: gzip, deflate, br
```

Each entry may carry a **quality value** (a preference score): `br;q=0.8` means "Brotli is fine, but I prefer something else a bit more." Quality is a number from 0 to 1. A quality of `0` means "never this one." An unparseable quality counts as 0 (refused) — the parser fails safe toward plain.

### Step 2: the wildcard star

An entry `*;q=0.5` means "anything you have counts at half preference." The star fills in for packings not named explicitly. An explicitly named packing always uses *its own* stated quality, never the star's.

### Step 3: identity is the always-available fallback

**Identity** is the standard technical term for "send it plain, no packing." It is always available (everyone can read plain). Its implicit quality is the *lowest* positive quality anyone stated — so if a visitor says `gzip;q=0.9, br;q=0.5`, identity sits at 0.5 (the minimum): the visitor clearly prefers packing to plainness, but plainness stays on the table at the weakest stated enthusiasm. An explicit `identity;q=1` beats every packing: the visitor really means "send it plain."

### Step 4: server preference breaks ties

Among packings that tie on quality, CP3's server order is fixed:

```text
br  →  gzip  →  deflate  →  identity
```

Brotli first (best ratio, section 4), then gzip (the universal classic), then deflate, then plain. Your visitor's stated qualities outrank this order: a visitor who rates gzip above Brotli gets gzip.

### Step 5: no asking note at all

If the request carries **no** `Accept-Encoding` header whatsoever, negotiation is skipped and the `enforceEncoding` option decides (default `identity`: stay plain). Section 11 is this option, with its one dangerous setting.

The chosen packing then passes the *gates* of section 12 (compressible kind? big enough? not already packed? not a partial slice?) before a single byte is packed. Negotiation picks a *candidate*; the gates decide whether packing happens.

### Negotiation worked examples (watch the five steps run)

Abstract steps stick better with concrete visitors. Three real-shaped `Accept-Encoding` notes, judged by the rules above:

**Visitor A — a modern browser:** `Accept-Encoding: gzip, deflate, br`

- Qualities: gzip 1.0, deflate 1.0, br 1.0 (unstated quality means full preference). Implicit identity sits at 1.0 (the minimum positive quality stated).
- Three-way tie at the top → server order breaks it: **Brotli wins**. This is why `curl --compressed` against a default CP3 server usually shows `Content-Encoding: br`.

**Visitor B — a picky client asking for gzip unless plain:** `Accept-Encoding: gzip;q=0.9, identity;q=0.4`

- gzip scores 0.9. Brotli/deflate are unnamed and no star appears, so they score 0. Identity was stated *explicitly* at 0.4, which beats the implicit rule.
- Best score is gzip (0.9): **gzip wins**. Note how the explicit identity preference did *not* drag gzip down — explicit scores are used as written; only the *implicit* identity inherits the minimum.

**Visitor C — the star asker:** `Accept-Encoding: *;q=0.5, gzip;q=0`

- gzip is explicitly refused (0) — the star does **not** resurrect it, because explicit entries outrank the star.
- Brotli and deflate inherit the star's 0.5. Implicit identity is also 0.5 (the minimum positive quality).
- Tie among br/deflate/identity at 0.5 → server order: **Brotli wins**.
- Change one character — `identity;q=0.9` instead — and identity (0.9) beats everything: **plain wins**, no packing, even though the visitor happily listed packings. That is the "explicit identity preference can beat an encoding" rule from the source, and it is how a privacy-conscious client says "bandwidth is free, send it plain."

Two corollaries worth memorizing:

- **No note at all** (header absent) never reaches this table: `enforceEncoding` decides (section 11, default plain).
- **An empty-but-present note** (the header sent with no entries) negotiates to identity by the implicit rule — the visitor sent the header with no usable entries, so plain is the safe reading. (In curl terms: `-H "Accept-Encoding:"` with an empty value is *present but empty*; omitting `-H` entirely is *absent*. The two cases differ.)

### What the winning packing then stamps

When packing actually happens (gates in section 12 passed), the response gains and loses headers in a fixed way — integrators reading raw responses should expect all four:

1. `Content-Encoding: br` (or `gzip`/`deflate`) is added.
2. Any pre-existing `Content-Encoding: identity` note is removed (replaced by the real stamp).
3. A strong `ETag` (`"abc"`) is weakened to `W/"abc"`: packed bytes are a *different representation* of the same resource, and the weak stamp says so honestly (a cache must not byte-compare packed and plain variants as identical).
4. `Vary: Accept-Encoding` is added (or appended to your existing `Vary` list) so caches key variants by the asking note.

## 4. The four packings compared (and which to pick)

| Packing | Stamp sent | Ratio on text | CPU cost | Compatibility | Pick it when |
| --- | --- | --- | --- | --- | --- |
| **Brotli** (`br`) | `Content-Encoding: br` | best (often smallest) | moderate at default quality; high at quality 9–11 | all modern browsers; CP3 `fetch` unpacks it | the default choice for text you serve to browsers |
| **gzip** | `Content-Encoding: gzip` | good | low–moderate | universal, decades old | you need the safest classic, or a client that lists only gzip |
| **deflate** | `Content-Encoding: deflate` | good (same engine as gzip, minus the wrapper) | low–moderate | universal as a *name*, with a historical ambiguity (raw stream vs wrapped) that CP3 resolves the modern way | rarely by hand; it is the fallback when a client asks for deflate but not gzip |
| **identity** | (no stamp) | none (bytes as-is) | zero | everyone, always | tiny bodies, already-packed media, live trickles, or "send it plain" requests |

**Recommendation, plainly:** leave the choice to negotiation (the default). Browsers that understand Brotli get the best ratio; older clients fall back to gzip automatically. Hand-pick only when you are tuning for a measured bottleneck (sections 7–10) or forcing a test (`enforceEncoding`, section 11).

One asymmetry to know: the packings above describe **server→visitor** packing. CP3 `fetch` *unpacks* all three on the way in, but never *packs* its request bodies — uploads are sent uncompressed unless you pack them yourself. Server compression is a response-side feature, full stop.

## 5. `threshold` — "only pack bodies at least this big"

```ts
compression({ threshold: 2048 });        // 2048 bytes
compression({ threshold: "1kb" });       // the default spelling (1024 bytes)
compression({ threshold: "1.5mb" });     // decimals allowed
compression({ threshold: 0 });           // pack everything (tests use this)
```

- **What it is:** the minimum *known* body size worth packing. Default: **1024 bytes** (written `"1kb"` in most examples).
- **Accepted forms:** a byte count (number; must be a whole, finite, non-negative number — fractional or negative counts are a `RangeError` at setup), or a size string: a number plus a unit — `b`, `kb`, `mb`, `gb`, `tb`, case-insensitive, 1024-based (`1kb` is 1024 bytes, `1mb` is 1024×1024). A bare numeric string means bytes. Any other unit is a `RangeError` naming `threshold`.
- **The unknown-size exception (important):** threshold only judges bodies whose size is *known before packing* — a buffered terminal answer, or a `Content-Length` you set. A streaming response of unknown length **starts packing with its first write** regardless of threshold (by the time enough bytes exist to judge, the head already promised... and the promise is the point: section 12). If your streams must respect a floor, set `Content-Length` before writing (then the floor applies) or use `filter`.
- **Tuning guidance:** the default 1 KiB is sane for pages and APIs. Lower it (or zero it) only for measured wins — every packed answer pays encoder setup and a `Vary` header; on a JSON API answering 200-byte bodies, packing is pure overhead. Raise it when your telemetry shows the compression middleware CPU-bound on small bodies.

## 6. `chunkSize` — the encoder's work-table size

```ts
compression({ chunkSize: 16384 }); // the default
compression({ chunkSize: 64 });    // the minimum (the test suites use it to exercise the loop)
```

- **What it is:** the size of the scratch buffer the encoder repeatedly packs into. Minimum **64 bytes**; smaller is a `RangeError` at setup.
- **What it does:** packing proceeds in bites. Each bite must fit the work table; bigger tables mean fewer encoder iterations. Output bytes are appended bite by bite — your visitor sees identical final bytes either way; only the *rhythm* changes.
- **Tuning guidance:** leave the default (16 KiB) unless you are chasing a measured edge. Smaller tables lower per-stream memory (a server packing a thousand concurrent streams holds a thousand work tables) at the cost of more loop iterations. Bigger tables do the opposite. This is a memory-versus-throughput dial, not a ratio dial: final bytes do not change with `chunkSize`.
- **Streaming note:** `chunkSize` does **not** delay delivery by itself — `res.flush()` still pushes pending packed output immediately. Latency is governed by flush discipline (response section), not table size.

### chunkSize under streaming

For a *buffered* answer (the common `res.text(...)` / `res.json(...)`), `chunkSize` is nearly invisible: the encoder chews the whole body through the work table in a tight internal loop and the visitor receives one packed answer. It shows only in CPU profile shape.

For a **streaming** answer (`res.write` pieces over time), the table interacts with your write rhythm:

1. Each `write` hands bytes to the encoder; the encoder produces output in `chunkSize` bites and appends them to the outgoing stream.
2. `flush()` forces a sync point: pending input is packed *now* and pushed, even mid-table. The cost (more framing, slightly worse ratio) is paid once per flush, not per `chunkSize`.
3. `end()` finishes the encoder (final flush mode) and closes the stream.

So the streaming tuning question is never really "chunkSize for latency" — it is "chunkSize for memory": `chunkSize × concurrent streams` bytes of scratch are live at any moment (plus each encoder's own state from sections 8/10). A server-sent-events fan-out with 2,000 held streams at the 16 KiB default carries ~32 MiB of scratch tables alone; `chunkSize: 1024` cuts that to ~2 MiB at the price of more encoder loop iterations per byte. Latency in that scenario is governed by your `flush()` calls, full stop — which is why the fixture pairs a minimum-size table (64) with explicit flushes to prove the loop.

**Rule:** buffered answers — leave it. Held-open streams at scale — shrink it and count `streams × chunkSize` before you tune anything else.

## 7. `level` — how much effort the compression middleware spends

```ts
compression({ level: 1 });  // fast, a bit larger
compression({ level: -1 }); // the default (the engine's own choice = 6)
compression({ level: 9 });  // slow, smallest gzip/deflate output
```

- **What it is:** the effort dial for the gzip/deflate engine specifically. Range **−1 … 9**; anything outside is a `RangeError` at setup. Default **−1**, meaning "engine default" (zlib's level 6 behavior).
- **The ladder in plain words:** `0` = store only (packing *off* in effort, though the wrapper still stamps the encoding — a test convenience, occasionally useful in tests); `1` = fastest, noticeably larger; `6` (the default's behavior) = balanced; `9` = maximum effort, smallest output, slowest. Between 1 and 9, each step trades more CPU for a little less size, with diminishing returns past 6 for typical text.
- **Brotli is *not* governed by `level`.** Brotli has its own quality dial (`brotli.params`, section 13; default quality 4). Setting `level` does nothing to Brotli output — a point that is frequently misread.
- **Tuning guidance:** measure your typical body at level 1 vs default vs 9 before touching this. On a busy API, level 1 often wins overall (tiny ratio loss, large CPU saving freed for real work). On a static site packed once per deploy... compression middlewares run per response in CP3, so even static files re-pack per request — level 9 on a hot route is a CPU cost. Default first; tune with numbers, not intuition.

## 8. `memLevel` — the compression middleware's desk memory (gzip/deflate only)

```ts
compression({ memLevel: 8 }); // the default
compression({ memLevel: 5 }); // the test fixture's choice: less desk, slightly worse packing
```

- **What it is:** the zlib memory level, **1 … 9**, default **8**. Out-of-range is a `RangeError` at setup.
- **What it does:** controls how much working memory the gzip/deflate encoder keeps for its internal matching tables. Higher = more memory per packing stream, with somewhat better speed/ratio behavior; lower = leaner streams.
- **Why it can matter:** remember the compression middleware is created **per response**. A server answering 500 concurrent packing streams at `memLevel: 9` holds 500 encoder states. If your profile shows memory pressure from packing, `memLevel` (and `windowBits`, next-but-one) are the dials that shrink each desk, trading a little ratio for a lot of headroom.
- **Brotli note:** `memLevel` does not govern Brotli (its memory is part of its own parameterization, section 13).

## 9. `strategy` — the compression middleware's matching personality (gzip/deflate only)

```ts
compression({ strategy: 0 }); // the default: balanced general-purpose matching
```

- **What it is:** the zlib strategy number, **0 … 4**, default **0** (the engine's default strategy). Out-of-range is a `RangeError` at setup.
- **The five personalities, in plain words:**
  1. `0` — **default**: general-purpose matching; right for almost everything.
  2. `1` — **filtered**: leans on statistics over exact long matches; tuned for data that was *filtered* before packing (values with noise removed, image-like rows). Can win on such data, loses on prose.
  3. `2` — **Huffman only**: skips the pattern-matching stage and only re-encodes symbols efficiently. Fast, lazy, larger output — a throughput emergency valve.
  4. `3` — **run-length only**: only collapses runs of the same byte (`aaaaaa` → short code). Built for image rows; on text it is nearly a no-op.
  5. `4` — **fixed tables**: uses a fixed Huffman table instead of building a custom one per block. Quicker on small inputs, slightly larger output.
- **Tuning guidance:** leave `0` unless you have *measured* a win for a specific payload shape (filtered numeric streams are the classic `1` success story). Strategy cannot rescue a bad `level`/`windowBits` choice; it tunes matching character, not effort.

## 10. `windowBits` — how far back the compression middleware remembers

```ts
compression({ windowBits: 15 }); // the default: 32 KiB of remembered text
compression({ windowBits: 12 }); // 4 KiB of memory (the test fixture's choice)
```

- **What it is:** the sliding-window size for gzip/deflate, **8 … 15**, default **15**. Out-of-range is a `RangeError` at setup.
- **What it does:** packing finds savings by remembering earlier stretches ("this exact 20-byte phrase appeared 8 KiB ago — emit a short back-reference"). The window is that memory of the past: `2^windowBits` bytes. 15 remembers 32 KiB back; 12 remembers 4 KiB; 9 (the effective floor — zlib promotes 8 to 9 for raw deflate, and gzip takes the promoted value explicitly) remembers 512 bytes.
- **Trade-offs:** bigger window = better ratio on large repetitive bodies, more memory per stream, and (mildly) more search work. Bigger than your typical body is pure waste: a 2 KiB JSON answer gains nothing from a 32 KiB memory. Match the window to your payloads: API JSON often saturates by 12–13; big HTML documents earn their 15.
- **Brotli note:** not governed by `windowBits` (Brotli's window is one of its `params`, section 13, and defaults inside the Brotli encoder).

## 11. `enforceEncoding` — what to do when the visitor never asked

```ts
compression({ enforceEncoding: "identity" }); // the default: stay plain
compression({ enforceEncoding: "gzip" });     // pack anyway (tests use this)
```

- **What it is:** the packing to use when the request carries **no** `Accept-Encoding` header at all. Legal values: `"identity"`, `"gzip"`, `"deflate"`, `"br"` — anything else is a `RangeError` at setup. (An alias note: a visitor asking for `x-gzip` is understood as gzip during negotiation.)
- **Why the default is plain:** packing for a visitor who never said they can unpack risks sending gibberish to a client that will display it raw. `identity` is the safe default — respect the silence.
- **When to force:** `"gzip"` with `threshold: 0` is the classic test-fixture move ("prove the compression middleware runs even without an asking note"), and a legitimate choice for closed systems where every client is known to unpack (your own CP3 fetch fleet, a controlled intranet). In open water, forcing is how you send packed bytes to a client that cannot unpack to a 2009-era proxy. Force deliberately, or not at all.
- **What it does not do:** `enforceEncoding` does not override an asking visitor's stated preferences. It only speaks when the note is entirely absent. (And the gates of section 12 still apply: forcing `gzip` never packs a JPEG by default, a 204, or an already-packed body.)

## 12. `filter` — your own gatekeeper (and the default gate it replaces)

```ts
compression({
  threshold: 0,
  filter: (req, res) => req.path === "/custom",
});
```

### The default gate (when you write no filter)

Without a `filter`, CP3 packs only when **all** of these hold. Read them as the checklist every response passes:

1. **Status allows it:** the status must be at least 200, and not one of 204, 205, 304, or 206. (206 partial slices must never be re-packed — the visitor asked for a piece.)
2. **No "do not touch" orders:** no `Content-Range` header, and no `Cache-Control: ... no-transform` note (a cache or origin saying "pass this byte-for-byte" is obeyed).
3. **Kind is packable:** the `Content-Type` is text-like — any `text/*`, any `*+json`/`*+xml` suffix type (`application/ld+json`), or one of these `application/*` subtypes: `json`, `xml`, `javascript`, `ecmascript`, `wasm`, `graphql`, `sql`, `x-www-form-urlencoded`, `x-ndjson`, `rtf`. (Yes, `wasm` is on the list — real-world Wasm modules are compressible in practice.) Everything else — images, archives, video, `application/octet-stream` — stays plain.
4. **Not already packed:** an existing non-identity `Content-Encoding` means "hands off, already packed by someone else."
5. **Not a HEAD answer** (headers only; there is no body to pack).
6. **Big enough:** a *known* size at or above `threshold` (section 5's exception: unknown-length streams start packing immediately).

The `Vary: Accept-Encoding` note is added as soon as the first three gates pass — even if a later gate (already-packed, HEAD) then declines. That is correct cache manners: the answer *could* have varied by the asking note, so caches must key on it. (If you supplied `Vary: Origin`, it becomes `Origin, Accept-Encoding`.)

### Writing your own gate

A custom `filter` **replaces** the default kind check wholesale (gates 1, 2, 4, 5, 6 still apply — only the kind decision becomes yours). Signature forms, all synchronous `→ boolean`:

```ts
filter: (req, res) => { ... }  // both gifts available
filter: (req) => { ... }       // request only
filter: () => true             // decided without either (rare)
```

"The request only" and "neither" forms are real: the runtime adapts to whichever arity you write. The compiler types the two-argument form as `(req, res) => boolean` and insists the return is a synchronous boolean.

**The classic opt-out pattern** (a per-request escape hatch), written the CP3 way:

```ts
app.use(compression({
  filter: (req) => (req.headers.get("x-no-compression") ?? "") === "",
}));
```

Read it as: "pack everything — unless this visitor pinned an `x-no-compression` header asking to be left plain." Returning `false` means "this response is sent uncompressed," full stop. Note what you gain and lose versus web-framework folklore: CP3 exports **no** ready-made default filter function to delegate to (there is no `compression.filter` to call). If you want "default behavior *plus* my extra condition," write the kind check yourself in the filter (the list in gate 3 above is the default to copy), or branch on `res.get("Content-Type")` inside your filter:

```ts
filter: (req, res) => {
  if ((req.headers.get("x-no-compression") ?? "") !== "") return false;
  const type = res.get("Content-Type");
  return type.startsWith("text/") || type.includes("json");
},
```

Common filter jobs: skip images even if a route mislabels them, force-pack one endpoint the default would skip (the test fixture packs an `application/octet-stream` answer this way by returning `true` for its path), or honor a debug header during incident response. One warning: because a custom filter replaces the kind check, `() => true` packs *everything* gate-passing — including the binary you swore you would never pack. Prefer the explicit condition.

### The opt-out pattern, line by line

The single most useful custom filter in real deployments is the per-request escape hatch. Here it is again, slowed to one idea per line:

```ts
filter: (req) => (req.headers.get("x-no-compression") ?? "") === "",
```

1. `(req) => ...` — the one-argument form. The runtime adapts: a filter declaring one parameter receives the request. (Two-parameter filters additionally receive `res`; zero-parameter filters receive neither. All three arities are supported by the runtime adapter, and the compiler types the two-argument form explicitly.)
2. `req.headers.get("x-no-compression")` — ask: did this visitor pin the opt-out note? `req.headers` is the server-side lower-cased Map, so the name is written lower-case. JavaScript-flavored note: this is the *request* headers Map, so `.get` follows Map habits — absent reads are guarded by the next step.
3. `?? ""` — when the note is absent, substitute the empty string. Now the value is always a string you can compare.
4. `=== ""` — the verdict: **empty (absent) is true → pack** (subject to the other gates); **any present value is false → send plain**, instantly, for this one request.

Why the header form instead of a path check? Paths are for *your* routing decisions; a request header is the *visitor's* decision ("this client cannot unpack, or I am debugging raw bytes"). Mixing the two audiences in one filter is how opt-outs get forgotten. Paths belong in mounts (`app.use("/raw", compression({ filter: () => false }))` — degenerate but clear) or in the two-argument form reading `req.path`, exactly as the test fixture's `/custom` gate does.

One more filter duty worth knowing: filters run **when the response head is ready** (first write or terminal send), synchronously, with headers already set by your handler. `res.get("Content-Type")` inside a filter therefore sees the handler's declared type — the exact moment the default gate reads it too. A filter that itself writes headers is too late to matter for packing decisions (the head is going out with this answer); keep filters as pure predicates.

Also know: when your filter returns `false`, the response declines **before** the `Vary` note is added (the kind gate is first). Default-gate declines in gates 4–5 still add `Vary`. Caches stay correct either way; the difference only shows in header inspection (section 16).

## 13. `brotli` params — Brotli's own dial box

```ts
compression({
  brotli: { params: { 1: 4 } },
});
```

- **What it is:** a `params` object whose keys are **Brotli encoder parameter numbers** and whose values are unsigned 32-bit numbers. CP3 stores them as `(number, value)` pairs and applies each to the Brotli encoder in order, at packing time. Key `1` is Brotli's quality parameter (range 0–11 in Brotli itself; CP3's default is **4**, set by the runtime *before* your params — so `{ 1: 9 }` overrides to maximum effort, `{ 1: 1 }` to fastest).
- **Invalid numbers fail loudly:** an unrecognized parameter number makes the encoder refuse setup and the request fails with a `RangeError` (`compression: invalid Brotli encoder parameter`) at first write. Non-numeric keys/values are stopped earlier, at compile time.
- **Other parameter numbers** exist in Brotli (window size, mode, block length, and friends — the Brotli `encode.h` header enumerates them). They are genuinely advanced: reach for quality first; touch the rest only with Brotli documentation open and a benchmark harness warm.
- **Automatic size hint:** when your body's size is known, CP3 whispers it to the encoder as a size hint before your params apply. No option needed; the hint just helps Brotli plan.
- **Remember:** `brotli.params` does nothing for gzip/deflate answers, exactly as `level` does nothing for Brotli. Each coding has its own option set; section 4's negotiation picks which box is in play per response.

## 14. Middleware ordering: position of the compression middleware

Compression is a filter on outgoing bytes, not a handler: it wraps `res` writes and packs as they happen. Position rules:

1. **Before the senders.** Register `compression()` before routes and helpers that produce the bodies you want packed. Registration order is walk order — a compression middleware installed after an answering route never sees that answer. (The config form has no compression key; `app.use(compression(...))` is the spelling.)
2. **Mounted compression middleware is specific.** `app.use("/assets", compression({...}))` packs only requests under `/assets`. The test fixture chains a forced mount, a custom-filter mount, then a global compression middleware — the first matching compression middleware to install itself wins for that response; later compression middlewares find the slot taken and stand down. Put specific mounts *before* the global one.
3. **The static-files trap (repeat after me):** `createServer({ static: "public" })` installs its static helper *at construction*. An `app.use(compression())` added afterwards runs **after** static serving in the line — static answers have already left, unpacked. To pack static files, register your own static helper *after* the compression middleware: `app.use(compression()); app.use(static("public"));`. (Section 15, example 2.)
4. **One compression middleware per response.** If two compression middlewares both engage (mounted + global), the first to reach the response owns its bytes; the second is a no-op for that request. This prevents double-packing by construction.
5. **Compression is response-side only.** It never packs request bodies (uploads are sent uncompressed — section 4's asymmetry). If you need packed *requests*, pack bytes yourself before `fetch` and label them; nothing here does it for you.

## 15. Three complete recipes

### Recipe A: a JSON API

Goal: pack sizeable JSON answers, leave small ones alone, spend CPU wisely.

```ts
import console from "std/console";
import { createServer, compression } from "std/network";

const app = createServer();
app.use(compression({ threshold: "1kb", level: 1 }));

app.get("/items", (req, res) => {
  const note = "repeated repeated repeated ".repeat(30);
  res.json({ items: ["a", "b", "c"], note: note });
});

app.listen(48237, () => console.log("listening"));
```

Why these choices: JSON is compressible by default (gate 3), the 1 KiB floor skips small answers, and `level: 1` keeps per-request CPU low on a hot API — the ratio loss versus default is small on typical JSON, the throughput win is not. Brotli answers (for visitors asking) use Brotli's own default quality 4; `level` steers only gzip/deflate visitors.

### Recipe B: a static site (packed files)

Goal: serve a `public/` directory with packing.

```ts
import console from "std/console";
import { createServer, compression, static } from "std/network";

const app = createServer();
app.use(compression());          // packer FIRST…
app.use(static("public"));       // …then the file server it feeds

app.listen(48237, () => console.log("listening"));
```

Why not `createServer({ static: "public" })` plus a later `app.use(compression())`? Construction-time helpers precede your later `use` calls in the line, so files would leave unpacked (section 14, trap 3). The manual order above is the working arrangement.

### Recipe C: an opt-out endpoint

Goal: pack a heavy report endpoint, but let support send the plain bytes when debugging with a raw client.

```ts
import console from "std/console";
import { createServer, compression } from "std/network";

const app = createServer();

// Global packer with a per-request escape hatch:
app.use(compression({
  filter: (req) => (req.headers.get("x-no-compression") ?? "") === "",
}));

app.get("/report", (req, res) => {
  res.type("text");
  res.text("report row, repeated\n".repeat(200));
});

app.listen(48237, () => console.log("listening"));
```

Debug with: `curl -H "x-no-compression: 1" -i http://localhost:48237/report` — now plain, by request. Note the filter here replaces the kind check with "always (gate permitting)": the endpoint's `text` type would pass the default gate anyway; the header is the only new condition. If your endpoint serves mixed kinds, add the kind condition from section 12 inside the same filter.

## 16. Debugging checklist: uncompressed responses

Work top to bottom; each line is a yes/no you can settle with `curl -i` (headers) in seconds:

1. **Did the visitor ask?** `curl -H "Accept-Encoding: gzip" -I http://localhost:48237/`
   Read the reply's `Content-Encoding`. Absent stamp + `Vary: Accept-Encoding` present = the compression middleware considered this response and a later gate declined. No `Vary` either = the compression middleware never engaged (wrong position in line, custom filter said no, or status/kind gates declined before `Vary`).
2. **Is it below the floor?** Known size under `threshold` (default 1024) stays plain. Test with `threshold: 0`, or a bigger body.
3. **Is the kind packable (or your filter saying yes)?** `Content-Type: image/png` (or `application/octet-stream`) declines by default. Check the stamp after fixing the type or the filter.
4. **Is there a do-not-touch order?** `Cache-Control: no-transform`, a `Content-Range` header, statuses 204/205/304/206, or HEAD — all decline by design.
5. **Already packed?** An existing non-identity `Content-Encoding` (set by you or an earlier helper) declines — no double-packing, ever.
6. **Did a custom filter say no?** Your predicate returned `false` (or the header it checks was present). Log inside the filter during debugging.
7. **Wrong middleware order?** Compression middleware registered after the answering route/static helper. Move it up (section 14).
8. **Reading the right line?** `Content-Encoding: identity` explicitly stamped by *your* handler means you (or your filter) chose plain while something upstream... check who stamps it. The compression middleware never stamps identity; it simply declines.

`curl --compressed -i` displays the decompressed body together with the headers. The body shown is post-decompression; the transmitted size is determined by the packed bytes. Packed responses typically lose `Content-Length` (the packed size is known only at the end) and are transmitted chunked or close-delimited. The absence of `Content-Length` on a packed response is normal behavior, not a defect.

## 17. Common mistakes, the decision table, and where to next

### Common pitfalls

| Mistake | What happens | Fix |
| --- | --- | --- |
| Compression middleware registered after routes | Answers leave plain; no error anywhere | `app.use(compression(...))` first |
| Expecting images/archives to shrink | They do not (by design) | That is correct behavior; pack text kinds |
| Threshold string with an *unknown* unit, like `"1k"` (spaces around the value are trimmed; the unit itself must be exact) | `RangeError` at setup | Spell units `b`, `kb`, `mb`, `gb`, `tb` |
| Tuning `level` to speed up Brotli | Nothing changes (Brotli has its own quality) | Use `brotli: { params: { 1: ... } }` |
| Setting `chunkSize: 32` | `RangeError` at setup (minimum 64) | Stay at or above 64 |
| Writing `filter: async (req) => ...` | Type error: filters are synchronous | Compute the boolean synchronously; headers are already parsed |
| Forcing `enforceEncoding: "gzip"` in open traffic | Visitors who cannot unpack get gibberish | Force only in closed/test systems |
| Packing a live trickle with constant `flush()` | Framing overhead, worse ratios | Flush on events (response page), not on a timer |
| Delegating to a mythical `compression.filter` | No such export in CP3 | Reproduce the default kind check in your filter (section 12) |

### The recap decision table

| Question | Default answer | Change it when |
| --- | --- | --- |
| threshold | 1024 bytes | hot small-body API (raise) / forced packing tests (0) |
| chunkSize | 16384 | extreme concurrency memory pressure (lower, ≥64) |
| level (gzip/deflate) | −1 (engine default ≈ 6) | CPU-bound (1) or size-obsessed batch (9), measured |
| memLevel | 8 | many concurrent streams, memory-bound (lower) |
| strategy | 0 | measured win on filtered/RLE-shaped data only |
| windowBits | 15 | small typical bodies (12–13) to save per-stream memory |
| enforceEncoding | `"identity"` | closed systems / tests only |
| filter | kind gate (section 12) | opt-outs, forced kinds, per-endpoint rules |
| brotli.params | quality 4 | measured Brotli tuning (quality first) |

### Recap in one breath

Asking note read → quality-weighted choice with Brotli-first ties → identity fallback → gates (status, kind, already-packed, HEAD, size) → pack with the negotiated engine → stamp `Content-Encoding`, weaken strong ETags (`"tag"` becomes `W/"tag"` — packed bytes are a *variant*, and the stamp now says so honestly), add `Vary: Accept-Encoding` for caches. Everything else on this page is tuning those five verbs.

### Next step

[CORS](./02-cors.md) — the browser's permission conversation, and the options that control it.
