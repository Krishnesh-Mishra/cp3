---
title: URL extensions
---
This page documents the detailed behaviour of [`std/url`](./url.md): RFC 3986 base resolution, normalization, IPv6 and userinfo handling, `application/x-www-form-urlencoded` serialization, and permissive percent-decoding. There are **no additional exported helpers** on this page: resolution and normalization are behaviour of the `URL` constructor (`new URL(input, base)`), not separate functions, and the table below restates the core surface so the rules can be read alongside the signatures. The import forms and signatures are those of the core page:

```ts
import { URL, URLSearchParams } from "std/url";
import url from "std/url";
```

`std/url/types` publishes the class names for type positions. The full treatment is in the [url-extensions guide](/standard-library/24-url-extensions); this page is a lookup table.

## API summary (exact types)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `new URL(input)` | `URL(input: string): URL` | An absolute address | `URL` | Parses it with an RFC 3986 parser. A relative input without a base, or unparseable input, throws a catchable `Error` (`TypeError: Invalid URL`). |
| `new URL(input, base)` | `URL(input: string, base: string): URL` | A (possibly relative) address and a base address | `URL` | Resolves the input against the base (rules below). The base must itself parse as absolute, or it throws. |
| `URL.href` | `href: string` | — | `string` | The serialised snapshot; pathless authority addresses serialise with `/`. |
| `URL.protocol` | `protocol: string` | — | `string` | Scheme plus trailing colon, lowercased. |
| `URL.host` | `host: string` | — | `string` | Hostname with port (IPv6 bracketed); `""` when there is no authority. |
| `URL.hostname` | `hostname: string` | — | `string` | Lowercased hostname, no port, no brackets. |
| `URL.port` | `port: string` | — | `string` | Port digits, or `""` when absent or the scheme default (80 for http/ws, 443 for https/wss). |
| `URL.pathname` | `pathname: string` | — | `string` | Path with dot segments removed; `"/"` for a pathless authority address. |
| `URL.search` | `search: string` | — | `string` | Query with leading `?`, or `""`. Not rewritten by `searchParams` changes. |
| `URL.hash` | `hash: string` | — | `string` | Fragment with leading `#`, or `""`. |
| `URL.origin` | `origin: string` | — | `string` | `scheme://host[:port]` for the special schemes (`http`, `https`, `ws`, `wss`, `ftp`); `""` otherwise, including `file:`. |
| `URL.username` / `URL.password` | `string` | — | `string` | Percent-encoded userinfo. The split happens at the last `@`, then the first `:`. |
| `URL.searchParams` | `searchParams: URLSearchParams` | — | `URLSearchParams` | The mutable query handle; changing it does not rewrite `search`/`href`. |
| `new URLSearchParams()` / `new URLSearchParams(query)` | `URLSearchParams(): URLSearchParams` / `URLSearchParams(query: string): URLSearchParams` | Nothing, or a query string to parse (a leading `?` is skipped; a part without `=` gets an empty value; `+` decodes as space) | `URLSearchParams` | Builds the query-pair list. |
| `sp.append` | `append(name: string, value: string): undefined` | A name and value | `undefined` | Appends a pair at the end. |
| `sp.get` / `getAll` / `has` | `get(name): string \| undefined`, `getAll(name): string[]`, `has(name): boolean` | A name | — | First value; all values in order; presence check. |
| `sp.set` | `set(name: string, value: string): undefined` | A name and value | `undefined` | Replaces the first occurrence, drops later duplicates; appends when absent. |
| `sp.delete` | `delete(name: string): boolean` | A name | `boolean` | Removes every pair with that name; answers whether anything was removed. |
| `sp.toString` | `toString(): string` | — | `string` | The `name=value&…` form (see the encoding rules below); no leading `?`. |
| `sp.entries` | `entries(): [string, string][]` | — | `[string, string][]` | The pairs in order. |
| `url.encodeURIComponent` / `url.decodeURIComponent` | `(value: string) => string` | Text to encode or decode | `string` | Component percent-encoding; the decode is permissive (bad escapes stay as written). |
| `url.encodeURI` / `url.decodeURI` | `(value: string) => string` | Text to encode or decode | `string` | Whole-address encoding (delimiters kept intact); permissive decode. |

## Base resolution

- **An absolute input wins.** If `input` has its own scheme, it is used as-is.
- **A network-path input** (`//host/path`) borrows only the scheme from the base.
- **An absolute-path input** (`/a/b`) borrows scheme + authority from the base and replaces the path.
- **A relative-path input** merges into the base path (its last segment is replaced), then dot segments are removed.
- **An empty input path** inherits the base path — and the base query too, but only when the input has no query of its own. The fragment always comes from the input.
- Inputs are trimmed of leading/trailing ASCII whitespace and control characters first. A scheme must look like `alpha (alphanumerics | + - .)*` before the first `:`; a non-conforming scheme, an empty host, or a non-digit port throws.

## Tidying rules

- Scheme and hostname are lowercased (ASCII). Dot segments are removed. Default ports are stripped (http/ws `80`, https/wss `443`). A pathless authority address reports and serialises its pathname as `"/"`.
- **IPv6 and userinfo:** `[::1]:8080` parses with `hostname` unbracketed (`::1`), `host` bracketed (`[::1]:8080`), and `port` separate. An unclosed bracket is treated as a (bogus) hostname rather than an error. A bare-number authority like `http://123/` is a hostname, not a port. Userinfo splits at the last `@`, then the first `:`; both parts are kept percent-encoded — decoding them is the caller's job.

## Query encoding rules

Pairs follow the form byte set: alphanumerics plus `* - . _` stay bare, a space encodes as `+`, everything else as uppercase `%HH`. When reading, `+` decodes to a space *before* `%HH` decoding (so a literal `%2B` still becomes `+`), and malformed `%HH` is kept as literal text. `toString()` joins pairs with `&`/`=` and adds no leading `?`.

Decoding everywhere on this page is **permissive**: a malformed percent escape does not by itself invalidate an address, and `decodeURIComponent`/`decodeURI` leave bad escapes untouched (deliberately unlike JavaScript's `URIError`). The error contract for construction is a catchable CP3 `Error` whose message is `"TypeError: Invalid URL"`.

## Limits

- No `URL` component setters and no live `search`/`href` rebinding (unlike the web platform). Read current values through `u.searchParams.get(...)`, or construct a new `URL`.
- No IDNA/punycode: non-ASCII hostnames are lowercased as bytes and kept as-is. Percent-encoding is byte-oriented over UTF-8.

Behavior details: [url-extensions guide](/standard-library/24-url-extensions)
