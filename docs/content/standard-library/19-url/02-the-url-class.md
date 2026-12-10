---
title: The URL class
---
## Definition

`URL` is the machine that cuts one address string into its labeled parts — and, when given a **base** address, works out what a relative address *really* points to. Think of `new URL(input, base)` as asking a librarian: "this note says `../books/x` — where, exactly, on the shelves is that?"

One design fact governs the whole chapter: **the ten parts are snapshots taken at construction.** `href`, `protocol`, `host`, ... are fixed strings computed once when the `URL` is built. There are no setters, and editing `searchParams` later does not rewrite `search` or `href` (chapter 03 gives the workaround). Snapshot thinking prevents a whole family of "why did not my edit show up?" bugs.

## Step 1: parse an absolute address

```ts
import { URL } from "std/url";

const u = new URL("https://example.com:8080/a/b?q=1#top");
```

The ten snapshot parts, read one by one:

| Part | Value for the example | Plain-words meaning |
| --- | --- | --- |
| `href` | `"https://example.com:8080/a/b?q=1#top"` | The whole serialized address |
| `protocol` | `"https:"` | Scheme **with trailing colon**, lowercased |
| `host` | `"example.com:8080"` | Hostname **with port when present** (IPv6 bracketed) |
| `hostname` | `"example.com"` | Hostname only — no port, no brackets |
| `port` | `"8080"` | Port digits, no colon; `""` when absent **or the scheme default** |
| `pathname` | `"/a/b"` | The path, dot segments removed |
| `search` | `"?q=1"` | Query **with leading `?`**, or `""` |
| `hash` | `"#top"` | Fragment **with leading `#`**, or `""` |
| `origin` | `"https://example.com:8080"` | `scheme://host[:port]` for special schemes; `""` otherwise |
| `username` / `password` | `""` / `""` | Percent-encoded userinfo pieces, split at last `@`, then first `:` |
| `toString()` | same as `href` | The serialized address |

Two parts deserve emphasis:

- **`origin`** exists only for the *special schemes* (`http`, `https`, `ws`, `wss`, `ftp`): `scheme://host[:port]`. For opaque schemes (`mailto:`, `data:`, ...) and `file:` it is `""` — there is no origin to name. Browsers use origin for same-origin security checks; here it is a computed snapshot, nothing more.
- **`port` hides defaults**: `https://example.com:443/` serializes *without* `:443`, and `port` reads `""`. Default ports (80 for http/ws, 443 for https/wss) are stripped during normalization (see [extensions](../24-url-extensions.md)).

`u.searchParams` is a live `URLSearchParams` handle for the parsed query — taught in chapter 03. Remember its quirk now: mutating it does **not** rewrite `u.search` or `u.href`. Read current values through the handle, or build a fresh `URL` when you need a re-serialized snapshot.

## Step 2: resolve against a base — `new URL(input, base)`

```ts
const page = new URL("../index.html", "https://example.com/a/b/page.html");
page.href; // "https://example.com/a/index.html"
```

The two-argument constructor implements RFC 3986 §5.2 relative resolution ("merge the note into the shelf address"):

1. **Absolute input** (own scheme) wins outright; its dot segments are removed.
2. **Authority-relative** (`//other.com/x`) inherits only the base's scheme.
3. **Absolute-path** (`/x`) inherits scheme+authority; replaces the path.
4. **Relative-path** (`c/d`, `../e`) merges into the base path (base's *last* segment is replaced by the input), then dot segments are removed.
5. **Empty-path input** inherits the base path; the query is inherited only when the input carries none; the fragment always comes from the input.

Failure behavior: relative input with **no base**, an unparseable base, an empty host in an authority, a non-digit port, or a scheme violating `alpha (alnum / + - .)*` before the first `:` all throw a catchable `Error` whose message is `"TypeError: Invalid URL"`. ASCII whitespace/C0 controls are trimmed from the ends of inputs before parsing.

## Step 3: normalization you get for free

Construction tidies the address deterministically (full rules in [extensions](../24-url-extensions.md)):

1. Scheme and hostname are **lowercased** (ASCII).
2. **Dot segments removed**: `/a/b/../c` becomes `/a/c`; `/./` collapses; trailing `/.`/`/..` resolve to `/`.
3. **Default ports stripped** (above).
4. A pathless authority URL (`https://example.com`) reports and serializes `pathname` as `"/"`.

Consequence: two differently-spelled inputs can yield identical `href`s. Comparing addresses by string equality therefore compares *normalized* forms — usually what you want, worth knowing when it is not.

### IPv6 and userinfo edges

- Bracketed IPv6 (`[::1]:8080`): `hostname` is unbracketed (`::1`), `host` bracketed (`[::1]:8080`), `port` separate. An *unclosed* bracket is treated as a (bogus) host rather than a throw — forgiving parser, know it before relying on strictness.
- Userinfo splits at the **last** `@`, then at the **first** `:` into username/password, kept percent-encoded (decoding is the caller's job — chapter 01's helpers).
- `href` serialization follows RFC 3986 §5.3 in the WHATWG reading: userinfo appears as `user:pass@` only when a password is present.

## Step 4: one combined example

```ts
import console from "std/console";
import { URL } from "std/url";

const u = new URL("https://user@example.com:443/a/../b?q=1#frag");
console.log(u.href);       // https://user@example.com/b?q=1#frag (normalized!)
console.log(u.protocol);   // https:
console.log(u.host);       // example.com (default :443 stripped)
console.log(u.port);       // ""
console.log(u.pathname);   // /b
console.log(u.origin);     // https://example.com
console.log(u.username);   // user

const resolved = new URL("c/d", "https://example.com/a/b/page");
console.log(resolved.href); // https://example.com/a/b/c/d

try {
  new URL("relative/only");
} catch (e) {
  console.log("relative input without base correctly threw");
}
```

Expected output:

```text
https://user@example.com/b?q=1#frag
https:
example.com

/b
https://example.com
user
https://example.com/a/b/c/d
relative input without base correctly threw
```

## How it works underneath

The parser is a hand-written RFC 3986 reader: trim C0/space at the ends, split scheme at the first pre-`/` colon (validated against the scheme grammar), split authority (last `@` for userinfo, first `:` inside userinfo for the password, bracketing for IPv6, digit-checked port), then path/query/fragment, apply §5.2 resolution when a base is present, §5.2.4 dot-segment removal, default-port stripping and ASCII lowercasing, and finally serialize per §5.3. The ten parts are stored as plain strings at construction — which is precisely why later `searchParams` edits cannot ripple into `href` (no live binding exists to ripple through). See [extensions](../24-url-extensions.md) for clause-by-clause details.

## Snapshot discipline

1. **No setters, no live binding.** `u.href = "..."` is a compile-time error (snapshot reads only). The WHATWG live-`searchParams` behavior (mutate params → `href` updates) is deliberately absent: read through the handle, or rebuild the `URL` from a freshly serialized string when a new snapshot must reflect edits.
2. **Equality is spelling-after-normalization.** `new URL("https://EXAMPLE.com:443/").href` equals the tidy form. If your security depends on *raw* input spelling, you are in the wrong layer — validate the raw text before parsing.
3. **Opaque schemes have no origin and no host.** `mailto:a@b` yields empty `host`/`origin` but a working `href`/`pathname`-style split per RFC. Code assuming every URL has a hostname breaks on these — check emptiness where it matters.
4. **No IDNA/punycode.** Non-ASCII hostnames are lowercased as bytes and kept as-is; internationalized-domain conversion is out of scope (see [extensions](../24-url-extensions.md)).

## API summary

| Member | In one sentence |
| --- | --- |
| `new URL(input)` | Parse an absolute URL; relative/unparseable input throws `TypeError: Invalid URL` |
| `new URL(input, base)` | Resolve input against an absolute base per RFC 3986 §5.2 |
| `href`, `protocol`, `host`, `hostname`, `port`, `pathname`, `search`, `hash`, `origin`, `username`, `password` | Construction-time snapshot strings (defaults/port rules in Steps 1–3) |
| `toString()` | The serialized URL — same value as `href` |
| `searchParams` | `URLSearchParams` handle for this URL's query (mutations do not rewrite `search`/`href`) |

## Recap

1. `new URL` parses once into ten snapshot strings; defaults stripped, dots removed, scheme/host lowercased.
2. Two-argument form resolves relatives against a base; no base + relative = thrown `TypeError: Invalid URL`.
3. `origin` exists only for special schemes; `port` is `""` when absent or default.
4. Snapshots never live-update: rebuild the `URL` to re-serialize after edits.

Next: [Query parameters](./03-query-parameters.md).
