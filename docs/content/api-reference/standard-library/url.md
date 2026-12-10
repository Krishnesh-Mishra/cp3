---
title: URL
---
A URL is a structured web address consisting of a scheme, authority, path, query and fragment, for example `"https://example.com:8080/docs?page=2#top"`. `std/url` parses such addresses into their components, provides query-string handling through `URLSearchParams`, and provides percent-encoding helpers for embedding arbitrary text in an address.

Both import forms are part of the surface (a *named* import for the two classes, the *default* import for everything together), and unknown members are compile-time errors:

```ts
import { URL, URLSearchParams } from "std/url";
import url from "std/url";
```

`std/url/types` publishes `URL` and `URLSearchParams` for type positions. Parsing follows RFC 3986 (see [URL extensions](./url-extensions.md) for base resolution and normalization). The full treatment is in the [url guide](/standard-library/19-url/); this page is a lookup table.

## Percent-encoding helpers

Percent-encoding replaces characters outside a safe set with `%HH` escapes (the byte's hexadecimal code), allowing arbitrary text to be embedded in an address.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `encodeURIComponent` | `encodeURIComponent(value: string): string` | Any text | `string` | Escapes everything except letters, digits and `- _ . ! ~ * ' ( )` — the strict form, for putting a value *inside* one piece of an address. Non-ASCII text is escaped byte by byte over UTF-8. |
| `decodeURIComponent` | `decodeURIComponent(value: string): string` | Percent-encoded text | `string` | Decodes `%HH` escapes back to characters. Malformed escapes are left exactly as written (there is no `URIError` here). |
| `encodeURI` | `encodeURI(value: string): string` | Any text | `string` | Escapes like the above, but leaves the address punctuation (`; / ? : @ & = + $ , #`) intact — for whole addresses that are mostly fine already. |
| `decodeURI` | `decodeURI(value: string): string` | Percent-encoded text | `string` | Decodes `%HH` escapes; malformed ones are left as written. |

## `URL` — one parsed address

`new URL(input: string, base?: string): URL` parses an address, resolving a relative `input` against `base` when given. A relative input without a base, or an unparseable input, throws a catchable `Error` (`TypeError: Invalid URL`).

| Name | Type | What it is |
| --- | --- | --- |
| `href` | `string` (read-only snapshot) | The whole address, re-serialised (default ports stripped, dot segments removed). |
| `protocol` | `string` | The scheme with its trailing colon, lowercased (`"https:"`). |
| `host` | `string` | Hostname with port when present (IPv6 bracketed); `""` when the address has no authority. |
| `hostname` | `string` | Just the hostname, lowercased, no port or brackets. |
| `port` | `string` | The port digits, or `""` when absent or equal to the scheme's default (80 for http/ws, 443 for https/wss). |
| `pathname` | `string` | The path with dot segments removed; `"/"` for a pathless authority address. |
| `search` | `string` | The query with its leading `?`, or `""`. |
| `hash` | `string` | The fragment with its leading `#`, or `""`. |
| `origin` | `string` | `scheme://host[:port]` for the special schemes; `""` otherwise. |
| `username` / `password` | `string` | The percent-encoded userinfo pieces (split at the last `@`, then the first `:`). |
| `searchParams` | `URLSearchParams` | A working handle over this address's query (next section). |
| `toString()` | `() => string` | The same serialisation as `href`. |

Important CP3 difference from the web platform: these ten pieces are **snapshots taken at construction**. There are no setters, and changing `searchParams` does *not* rewrite `search` or `href` — build a new `URL` when you need a fresh snapshot.

## `URLSearchParams` — the query-string editor

`new URLSearchParams()` makes an empty list; `new URLSearchParams(query: string)` parses a query string (`name=value&…`, skipping a leading `?` when present). Pairs follow the form-encoding byte set: letters, digits and `* - . _` stay bare, a space becomes `+`, everything else becomes uppercase `%HH`. When reading, `+` means space and malformed `%HH` stays literal text.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `append` | `append(name: string, value: string): undefined` | A name and value | `undefined` | Adds a pair at the end (duplicate names are kept). |
| `get` | `get(name: string): string \| undefined` | A name | `string \| undefined` | The first value stored under that name, or `undefined`. |
| `getAll` | `getAll(name: string): string[]` | A name | `string[]` | Every value under that name, in order. |
| `has` | `has(name: string): boolean` | A name | `boolean` | Yes if the name is present. |
| `set` | `set(name: string, value: string): undefined` | A name and value | `undefined` | Replaces the first occurrence and drops later duplicates; appends when the name is absent. |
| `delete` | `delete(name: string): boolean` | A name | `boolean` | Removes every pair with that name; answers whether anything was removed. |
| `toString` | `toString(): string` | — | `string` | The pairs serialised as `a=1&b=2` (no leading `?`). |
| `entries` | `entries(): [string, string][]` | — | `[string, string][]` | The pairs as `[name, value]` tuples, in order. |

Behavior details: [url guide](/standard-library/19-url/)
