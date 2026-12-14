---
title: "CORS"
---
## Definition: browser-enforced cross-origin permission

A web page served from one origin may attempt to fetch from a different origin (a different protocol/host/port combination). Browsers do not permit such reads by default; the server must explicitly grant permission through CORS response headers. Two request classes exist:

- **Simple requests** (for example plain GETs and simple POSTs without custom headers): the browser sends the request, but conceals the response from the page's JavaScript unless the response carries a granting header of the form `Access-Control-Allow-Origin` naming the page's origin (or the wildcard `*`, subject to the credentials exception below).
- **Non-simple requests** (custom headers, JSON bodies with special content types, or non-simple methods): the browser does not send the real request until the server has pre-approved it. It first sends a **preflight** request — an `OPTIONS` request asking whether the intended method and headers are permitted — and sends the real request only if the preflight answer grants permission.

**CORS** (Cross-Origin Resource Sharing) is the name of this permission system. The server's obligation is limited to two actions: attach permission headers to responses, and answer preflights. CP3's `cors()` middleware performs both. This page defines the protocol first, then documents every option CP3 provides — a shorter list than comparable web-framework libraries offer, and the differences are material.

**Term definitions:**

- **Origin** — the combination of protocol + host + port identifying where a page originated, for example `https://app.example.com`. Two pages share an origin only if all three components match.
- **Preflight** — the browser's advance permission request: an `OPTIONS` request carrying `Origin` and `Access-Control-Request-Method` headers. It carries no application data.
- **Credentials** — cookies or authorization data attached to cross-origin requests when the page requests them. Credentialed reads require stricter permission headers (see `credentials` below).

## The protocol, end to end

Consider a page at `https://app.example.com` issuing a POST with a JSON body, an `x-token` header, and cookies to `https://api.example.com/items`:

1. The browser detects a cross-origin, non-simple request. A preflight is required.
2. The browser sends `OPTIONS /items` with `Origin: https://app.example.com` and `Access-Control-Request-Method: POST`, plus the list of headers it intends to send.
3. The server's CORS helper answers without invoking any handler: status `204`, with permission headers stating which origins may read, which methods, and which headers are permitted, and how long the browser may cache the answer (`Access-Control-Max-Age`).
4. The browser evaluates its questions against those headers:
   - Is the page's origin permitted? (The header must name the origin, or be the wildcard `*` — with the credentials exception below.)
   - Is the method permitted? Are the custom headers permitted?
   - If all conditions hold, the permission is cached for the max-age interval and the real `POST` is sent.
   - If any condition fails, the page's fetch fails with a CORS error in the browser console. The handler never runs.
5. The real POST executes the handler. The helper also attaches the permission headers to this response, because for simple requests (which involve no preflight) the headers on the real response constitute the browser's only permission check.

Two consequences follow directly:

- **Preflights never reach handlers** when the helper is installed in front of them. A handler registered for `OPTIONS` does not run for preflight requests (see the pitfalls section below).
- **CORS errors are browser-side decisions.** The request may have failed before the server was properly asked. The browser console is the first diagnostic source; the response headers are the second (inspectable with curl).

## Two spellings, identical options

```ts
// Spelling A: config at construction (installed first, before your own helpers)
const app = createServer({ cors: { origin: "https://app.example.com" } });

// Spelling B: middleware in the line, wherever you register it
const app2 = createServer();
app2.use(cors({ origin: "https://app.example.com" }));
```

Both build the same options and install the same helper: stamp notes on every answer, answer every `OPTIONS` request with 204 and no `next()`. Spelling A additionally guarantees position: config helpers (limit → cors → static) are installed at construction, before anything you `app.use` afterwards.

## Every option, one by one (the complete CP3 list)

CP3's CORS options object has exactly **five** fields. Here is each, with its default, its plain meaning, and its sharp edges.

### `origin` — which pages may read you (default: `"*"`)

- **What it is:** a single string stamped **verbatim** as the `Access-Control-Allow-Origin` note on every answer.
- `"*"` (the default) means "any page, anywhere, may read my (non-credentialed) answers." Right for public APIs meant to be read by anyone.
- `"https://app.example.com"` means exactly that origin. The string is compared by the *browser*, not by your server: CP3 does no matching, parsing, or reflection of the request's `Origin` header. Whatever you write is what every visitor is told.
- **Sharp edge — credentials:** when `credentials: true` (below), the wildcard `*` is *invalid* in browsers' eyes for credentialed reads: the browser rejects the answer even though your note says `*`. There is no "echo whatever origin asked, but only for credentialed calls" mode in CP3's helper today (see the honesty box at the end). For credentialed APIs, name the one true origin explicitly.
- **Sharp edge — shape:** write the origin exactly as the browser spells it: scheme + host + port, no path, no trailing slash (`https://app.example.com`, not `https://app.example.com/`). A slash here is a silent mismatch in the browser, of the invisible-to-your-server kind.

### `methods` — which verbs preflight may approve (default: `"GET,POST,PUT,PATCH,DELETE,OPTIONS"`)

- **What it is:** the string stamped as `Access-Control-Allow-Methods` — your advertised verb list, given as one comma-filled string.
- It is advice the browser enforces at preflight time. Your *handlers* still decide what actually runs; this list only decides what the browser will attempt.
- Write exactly the verbs you serve cross-origin (the test fixture uses `"GET,POST"` for a two-verb API). Listing verbs you do not serve is harmless but sloppy; omitting one you do serve blocks pages at preflight with a console error that never mentions your server's routes.
- Comma + no spaces is the conventional spelling (`"GET,POST"`); the browser parses either, but match the examples.

### `headers` — which custom request headers are approved (default: `""`, omitted)

- **What it is:** the string stamped as `Access-Control-Allow-Headers` — extra request headers (beyond simple ones) pages may send: tokens, versioning stamps, content types.
- **Default behavior:** empty means the note is **omitted entirely**. With no note, a preflight asking about `x-token` fails in the browser. For any API using custom headers cross-origin, set this explicitly, e.g. `"content-type,x-token"` (the fixture style), listing every custom header your pages send.
- **No reflection:** unlike some frameworks, CP3 never mirrors the preflight's requested-headers list back automatically. What you list is what is allowed — enumerate honestly, and keep the list synced with what your pages actually send.
- Note the naming: the CP3 option is `headers`. Framework folklore writes `allowedHeaders` — that key does not exist here (see the honesty box).

### `credentials` — may cookies ride along? (default: `false`)

- **What it is:** when `true`, the helper stamps `Access-Control-Allow-Credentials: true` — "pages may make credentialed calls (cookies attached) and still read my answers."
- **When to set it:** your cross-origin pages carry session cookies or authorization (and the page's fetch opts into credentials). Without it, browsers strip/withhold credentialed reads.
- **Sharp edge (repeats, because it bites):** `credentials: true` together with `origin: "*"` is a browser-side rejection. Name the single origin. This combination is the number-one CORS misconfiguration in the wild; CP3 stamps both notes faithfully and lets the browser be the bearer of bad news — which is why it feels like "my server says yes but the page says no."
- Security thought, not just mechanics: credentialed cross-origin permission is a real trust grant. Only enable it for origins you actually trust.

### `maxAge` — how long the browser may skip preflighting (default: `0`, omitted)

- **What it is:** seconds the browser may cache this preflight answer (`Access-Control-Max-Age`). Only values greater than 0 stamp the note; `0` (the default) omits it, and browsers then apply their own small default caching.
- **Why it exists:** every fancy cross-origin call starts with a preflight request. A cached permission (say 600 seconds, the fixture's value) means one preflight per ten minutes per permission instead of one per call — a real latency saving for frequent requests.
- **Tuning guidance:** minutes-to-an-hour for stable APIs (600 is a fine start). Shorter (60) while you are still changing permissions during development — cached "no" answers are a classic debugging ghost (see pitfalls). Longer only when permissions are frozen and preflight traffic measurably hurts.

## What CP3's CORS does *not* have (folklore checklist)

Web CORS libraries (Express `cors` and cousins) offer more options. CP3's landed helper has exactly the five above. These familiar names **do not exist** — writing them is either a type error or a silently-ignored key, depending on the spelling path:

- `allowedHeaders` → CP3 spells it `headers` (above).
- `exposedHeaders` (which *response* headers pages may read) → **absent**. Cross-origin pages see only simple response headers by default; there is no CP3 option to expose more. (Plan APIs accordingly: put important values in the body, not in fancy response headers.)
- `preflightContinue` (let preflights reach your handlers) → **absent**. Preflights are always answered by the helper (204, chain ends).
- `optionsSuccessStatus` (choose the preflight status) → **absent**. The answer is always **204**.
- Origin functions/regexes/arrays/reflection → **absent**. `origin` is one literal string, stamped verbatim.
- `Vary` stamping → **absent** in the landed helper. (Cache correctness note below.)

> Reachability note: the source tree contains a second, more validating CORS implementation under `webserver/config/` (origin reflection with credentials, origin allowlists, `Vary` stamps, preflight detection). It is **not wired** into `std/network` today — no CP3 spelling reaches it, and its translation unit is not linked into the `std/network` build. CP3 programs get the five-option helper documented on this page. If you meet the other implementation's names in runtime sources, that is why this page does not teach them.

## The preflight flow, as a diagram in prose

```text
Page (origin A) wants fancy knock to your server
    │
    ├─① browser sends OPTIONS + Origin: A + Access-Control-Request-Method
    │      (your cors helper is in front: it answers here)
    ├─② helper stamps: Allow-Origin / Allow-Methods / Allow-Headers
    │      (+ Allow-Credentials if on, + Max-Age if set)
    ├─③ helper answers 204 EMPTY — your handlers never run
    │
    ├─④ browser judges: origin ok? method listed? headers listed?
    │      no  → page fetch fails (console CORS error); real knock never sent
    │      yes → permission cached for maxAge seconds
    │
    └─⑤ browser sends the real knock ──> helper stamps the same notes
           on your handler's answer ──> page JavaScript may read it
```

And the simple-request path (no preflight): the real request goes straight to your handler; the helper's notes on its answer are the browser's permission check (steps ⑤ without ①–④).

## Combined examples

### Public read-only API (any page may read)

```ts
const app = createServer({ cors: {} });
// defaults: origin "*", the standard six verbs, no credentials, no header allowance
app.get("/public", (req, res) => { res.json({ ok: true }); });
```

### Credentialed app API (one trusted page, custom token header)

```ts
import { createServer, cors } from "std/network";

const app = createServer();
app.use(cors({
  origin: "https://app.example.com",   // named, because credentials are on
  methods: "GET,POST",
  headers: "content-type,x-token",
  credentials: true,
  maxAge: 600,
}));

app.get("/me", (req, res) => { res.json({ name: "ada" }); });
```

Walk the preflight for `GET /me` with an `x-token` header: browser asks about GET + x-token → notes approve both, credentials allowed, cache 600 s → real GET runs → answer stamped → page reads it. (The test fixture pins this exact configuration's wire notes.)

### Debugging with curl (see what the browser sees)

```text
# Preflight, exactly as a browser asks it:
curl -i -X OPTIONS http://localhost:48237/me \
  -H "Origin: https://app.example.com" \
  -H "Access-Control-Request-Method: GET" \
  -H "Access-Control-Request-Headers: x-token"

# Look for: HTTP 204, allow-origin naming your origin,
# allow-methods listing GET, allow-headers listing x-token,
# allow-credentials: true, max-age: 600.
```

If curl shows perfect notes but the page still fails, suspect the browser-side trio: wrong origin spelling (trailing slash), `*` with credentials, or a cached refusal from an earlier configuration (clear it: hard-reload / fresh profile, or wait out max-age).

## Common pitfalls

1. **`origin: "*"` + `credentials: true`.** Browser rejects. Name the origin.
2. **Trailing slash on origin.** `https://app.example.com/` never matches. No slash.
3. **Forgetting `headers` for custom headers.** Preflight fails in the page, never reaching your server. List every custom header.
4. **Your own OPTIONS routes never run.** The helper answers *every* OPTIONS request with 204 before routes. If you need a custom OPTIONS endpoint, do not install `cors()` in front of it (or accept the helper's answer as the endpoint).
5. **Cached refusals during development.** Set a small `maxAge` (or 0) while iterating on permissions; browsers honor preflight caches stubbornly.
6. **Expecting `Vary` correctness from the helper.** The landed helper stamps no `Vary` notes. If a shared cache sits in front and answers vary by origin, add `res.vary("Origin")` in your own middleware for those routes. (Compression *does* stamp its `Vary: Accept-Encoding` — different helper, different habit.)
7. **Frequent misconceptions.** `allowedHeaders`, `exposedHeaders`, `preflightContinue`, `optionsSuccessStatus`, origin arrays/functions: not in CP3. Use the five actual options.
8. **Order surprises.** Config CORS is installed at construction (first in the line). A *later* `app.use(cors({...}))` does not replace it: for preflight requests the first helper answers 204 and the second never runs at all. Install CORS once, in one spelling.

## Simple vs fancy requests (when preflight happens at all)

The browser preflights only *non-simple* requests. A request is simple when all hold: verb is GET/HEAD/POST; headers are only simple ones (accept, accept-language, content-language, content-type with a simple value like `text/plain` or form-urlencoded); no custom headers. Everything else — PUT/DELETE/PATCH, `application/json` bodies, `x-` headers, Authorization — preflights first. That is why "my GET works cross-origin but my POST with a token header fails" is the classic report: the GET never preflighted (and if it worked, your origin note is fine); the POST is dying at step ④, before your server saw data. Diagnose at the preflight (curl above), not in the handler.

## Why the note is stamped verbatim

The helper's literalism (one string, stamped as-is, no request consultation) is a deliberate simplicity: the permission policy is data you publish, re-evaluated by every browser, instead of a per-request decision your server re-litigates. The costs are the sharp edges above (no reflection, no lists); the benefit is that the wire notes are *exactly* the object you wrote — greppable in code, identical in curl, no hidden state. When per-request origin decisions someday matter (multi-tenant APIs), that is a middleware *you* write with `req.headers.get("origin")` — page 5 teaches the shape.

## Next step

[Static files](./03-static-files.md) — serving a directory from disk, fenced against escapes.
