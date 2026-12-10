---
title: URL and query strings
---
## Definition

A **URL** (Uniform Resource Locator) is a web address written as one text string. Take the most familiar specimen and label its parts:

```text
https://user:pass@example.com:8080/a/b?q=1#top
│      │    │      │          │ │    │  │ │
│      │    │      │          │ │    │  │ └─ hash (fragment): "#top" — the part after #
│      │    │      │          │ │    │  └──── search (query): "?q=1" — the part after ?
│      │    │      │          │ │    └─────── pathname: "/a/b"
│      │    │      │          │ └──────────── port: "8080"
│      │    │      │          └────────────── hostname: "example.com"
│      │    │      └───────────────────────── host: "example.com:8080" (hostname + port)
│      │    └──────────────────────────────── password: "pass"
│      └───────────────────────────────────── username: "user"
└──────────────────────────────────────────── protocol (scheme): "https:"
```

In plain words: the protocol says *which language* the conversation uses (https = encrypted web), the host says *which computer*, the port says *which door* on that computer, the pathname says *which room*, the search/query carries *question-and-answer form data* ("q=1"), and the hash is a *bookmark* within the page (never sent to the server).

Two module-level ideas carry everything:

1. **Percent-encoding** — the escape system for text that cannot appear raw in a URL. A space becomes `%20`, non-ASCII letters become their UTF-8 bytes spelled `%HH` each. Chapter 01 teaches the helpers.
2. **Snapshots** — `new URL(...)` parses once, at construction, into ten fixed string parts. They never change afterward (there are no setters), and `searchParams` mutations do not rewrite `search`/`href` (the famous quirk, chapter 02 explains the workaround). The query *pairs* themselves are manipulated through `URLSearchParams` (chapter 03).

This module is the RFC 3986 parser plus the familiar `URL`/`URLSearchParams` surface. Deeper corners — base-resolution arithmetic, normalization details, form-urlencoded byte rules — are gathered in [URL extensions](../24-url-extensions.md), which cross-references these chapters.

## Step 0: Import

```ts
import { URL, URLSearchParams } from "std/url";
import url from "std/url";
```

Two import shapes, both supported: **named** `{ URL, URLSearchParams }` for the classes, and the **default** namespace `url` for the percent-encoding helpers (`url.encodeURIComponent`, etc.). (Type-only spellings exist too: `std/url/types` — see the [overview](../00-overview.md).)

## The three chapters

1. [Percent-encoding helpers](./01-percent-encoding.md) — `encodeURI`, `encodeURIComponent`, and their decoders.
2. [The URL class](./02-the-url-class.md) — parsing, base resolution, the ten snapshot parts, `href`/`origin`.
3. [Query parameters](./03-query-parameters.md) — `URLSearchParams`: get/getAll/set/append/delete/entries.

## Combined example

```ts
const u = new URL("https://example.com/a/b?q=hello%20world#top");
console.log(u.protocol, u.hostname, u.pathname); // https: example.com /a/b
console.log(u.searchParams.get("q"));            // hello world
console.log(url.encodeURIComponent("a b&c"));    // a%20b%26c
```

Expected output:

```text
https: example.com /a/b
hello world
a%20b%26c
```

## Recap and next step

1. A URL is protocol + host(+port) + pathname + query + fragment; userinfo may prefix the host.
2. `URL` parts are construction-time snapshots — stable, read-only, never live-rebound.
3. Percent-encoding escapes unsafe bytes as `%HH`; query data is edited via `URLSearchParams`, not by rewriting strings.

Next: [Percent-encoding helpers](./01-percent-encoding.md).
