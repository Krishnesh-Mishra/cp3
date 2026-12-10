---
title: "Static files"
---
## Definition

**Static files** are files that sit on disk unchanged — HTML pages, stylesheets, images, downloads — as opposed to answers your code builds per request. Serving them by hand ("read this file, send those bytes") in every handler is tedious and error-prone. The **static middleware** does it for a whole directory:

```ts
import { createServer, static } from "std/network";

const app = createServer({ static: "public" });
```

or, as a line entry you control precisely:

```ts
const app = createServer();
app.use(static("public"));
```

Both spellings install the same helper. It answers requests for files under `public/` and politely steps aside (`next()`) for everything else, so your routes still handle the rest of the site.

## How a request is answered (and when it is not)

For each request, the helper asks three questions, in order:

1. **Is it a GET or HEAD request?** Any other verb steps aside immediately (`next()`). File serving is read-only here.
2. **Does the address name a real file inside the directory?** The requested path is resolved against your directory and canonicalized (`.`/`..` segments folded). The result must still be *inside* the directory and must name a regular file. A miss, a directory, or an escape attempt steps aside (`next()`).
3. **Serve it.** The file's bytes go out via the same machinery as `res.sendFile` (content type inferred from the extension).

If the helper steps aside (miss, non-GET, directory, escape), your later routes handle the request; if nothing answers, the server's automatic 404 closes the story. That fallthrough is a feature: APIs and static files share one door, with files winning only when they truly exist.

## The fence: traversal refused

The security heart of the helper, in plain words: a visitor asking for `/../secret.txt` or `/sub/../../etc/passwd`-style addresses must never receive files outside `public/`. The helper canonicalizes the joined path and checks containment *after* folding: if the result is not inside your directory, it is a miss (fallthrough → typically 404), never a serve.

Watch out for: reaching for `res.sendFile(req.path)` in your own handler instead. `sendFile` serves exactly what you name — the fence is the static helper's job. Use the helper for directories; use `sendFile` for one known file (response section).

## Both spellings, exactly

### Config form: `createServer({ static: ... })`

- `static: "public"` — a directory path string.
- `static: { dir: "public" }` — the object form; CP3's config lowering reads the `dir` key. Other keys in that object are **ignored** by the landed lowering (there is no index/etag/maxAge/fallthrough configuration in CP3's static helper today — see the honesty box).
- Installed at construction, in the config order: body limit → CORS → static. Your later `app.use` helpers run after it.

### Middleware form: `app.use(static(dir))`

- `static(dir)` with one directory argument. Position in the line is yours to choose — which matters for compression-before-static (the [compression page](./01-compression.md) arranging recipe B) and for "API routes first, files second" layouts.

## Provided behavior and limitations

- **You get:** GET/HEAD file serving, extension-based content types (via the file sender), traversal fencing, and clean fallthrough on misses. Directory requests are misses (no index file is served — pin your own `/` route if you want one).
- **You do not get:** ETag/`If-None-Match` 304 handling, `Cache-Control`/`maxAge` stamping, range requests, or directory listing (there is none — a miss is a miss). If you need cache validators, stamp them in a wrapper helper or serve the file yourself after your own checks.
- **HEAD requests** run the helper like GET (headers computed the same); the dispatcher suppresses body bytes for HEAD answers.

## Composition patterns

- **Files first, API after:** static installed early wins its files; everything else falls through to your routes. Good for sites that are mostly files.
- **API first, files as fallback:** pin API routes first, static helper last (before your catch-all middleware). Misses in the API walk land in files; misses in files land in your 404 route. Good for apps.
- **Packed files:** register `compression()` *before* the static helper (either form — but note the config form installs static at construction, so for packed files use the middleware form for static and order the compression middleware first). Recipe B on the [compression page](./01-compression.md) shows the arrangement.

## Common pitfalls

1. **Expecting POST to a file path to serve the file.** GET/HEAD only; other verbs fall through.
2. **Expecting `/` to serve `index.html`.** Directories are misses. Pin a `/` route (often `res.sendFile("public/index.html")`) if you want it.
3. **Serving a directory broader than you mean.** The fence is the directory you chose — choose it narrowly.
4. **Hand-rolling file serving with `sendFile(req.path)`.** You just rebuilt the helper without the fence.
5. **Compression after config-static.** Files leave plain (ordering trap from the compression page).

## Next step

[Body limit](./04-body-limit.md) — refusing oversize bodies before they cost you anything.
