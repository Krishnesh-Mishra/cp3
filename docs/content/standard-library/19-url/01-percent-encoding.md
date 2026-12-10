---
title: Percent-encoding helpers
---
## Definition

URLs are built from a small, picky alphabet. Characters like spaces, `&`, `=`, and accented letters are not allowed to appear raw inside an address — they would be misread as structure (an `&` means "next query pair", a `?` starts the query). The escape system is called **percent-encoding**: every unsafe **byte** is spelled as a percent sign followed by two hex digits (`%HH`).

Two examples before the rules:

- A space inside a query value → `%20`.
- The letter `é` (UTF-8 bytes 0xC3 0xA9) → `%C3%A9` — byte by byte, because encoding is byte-oriented over UTF-8 text.

CP3 offers four helpers in two pairs. The pair you choose depends on one question: **"Am I escaping a whole address, or one piece of it?"**

## Step 1: the component pair — `encodeURIComponent` / `decodeURIComponent`

```ts
import url from "std/url";

url.encodeURIComponent("a b&c=d"); // "a%20b%26c%3Dd"
url.decodeURIComponent("a%20b%26c%3Dd"); // "a b&c=d"
```

Step by step:

1. `encodeURIComponent` escapes **everything except** the always-safe set: letters, digits, and `- _ . ! ~ * ' ( )`. Space, `&`, `=`, `/`, `?` — all become `%HH`.
2. Use it for a *single value* being placed inside a query string or path segment: a search term, a filename, a token. This is the "put this text safely inside one slot" tool.
3. `decodeURIComponent` reverses `%HH` escapes (hex case-insensitive) back into bytes/text.

Common pitfall: using this pair on a *whole URL* — it escapes the `://` and slashes into meaninglessness. Whole-address escaping is the URI pair's job (next step).

## Step 2: the whole-address pair — `encodeURI` / `decodeURI`

```ts
url.encodeURI("https://example.com/a b?q=hello world"); // "https://example.com/a%20b?q=hello%20world"
url.decodeURI("https://example.com/a%20b?q=hello%20world"); // back to the readable form
```

1. `encodeURI` escapes unsafe bytes **but leaves the URI delimiters intact**: `; / ? : @ & = + $ , #`. Structure survives; only genuinely unsafe characters (spaces, non-ASCII bytes, controls) are escaped.
2. Use it to tidy a complete address for transport/display, never to build a query value (the `&`/`=` you needed escaped would pass through untouched).

Rule: *Component* pair = escape one piece (structure chars included). *URI* pair = escape a whole address (structure preserved).

## Step 3: malformed escapes are forgiven on decode

```ts
url.decodeURIComponent("100% sure %2"); // "100% sure %2" — malformed sequences left as-is
```

Unlike ECMAScript (which throws `URIError` on malformed escapes), CP3 decoding is **permissive**: a `%` not followed by two hex digits is copied through as literal text. `URL` construction follows the same stance (a malformed escape in the input does not by itself invalidate the URL — see [extensions](../24-url-extensions.md)). Consequence: decode-then-compare round trips are forgiving, but *validation* of untrusted escapes is your code's job if your application needs strictness.

Also note the byte orientation: encoding iterates the string's **UTF-8 bytes**, so non-ASCII input becomes one `%HH` per byte (`é` → `%C3%A9`). Decoding reassembles bytes back into text per [text encoding](../20-text.md) rules.

## Step 4: one combined example

```ts
import console from "std/console";
import url from "std/url";

const term = "héllo & goodbye";
const encoded = url.encodeURIComponent(term);
console.log(encoded);                          // h%C3%A9llo%20%26%20goodbye
console.log(url.decodeURIComponent(encoded));  // héllo & goodbye
console.log(url.encodeURI("https://ex.com/" + term)); // .../h%C3%A9llo%20&%20goodbye (& kept: delimiter)
```

Expected output:

```text
h%C3%A9llo%20%26%20goodbye
héllo & goodbye
https://ex.com/h%C3%A9llo%20&%20goodbye
```

Notice the last line: `&` survived `encodeURI` *because it is a delimiter* — exactly why whole-address encoding must never be used to escape a query value.

## How it works underneath

Each helper walks the input's UTF-8 bytes. Encoders either pass safe bytes through (component set, or component-plus-delimiters for the URI pair) or spell each other byte as uppercase `%HH`. Decoders scan for `%` + two hex digits (either letter case) and emit the decoded byte; anything else, including broken escapes, passes through literally. No IDNA/punycode conversion happens anywhere in this module — non-ASCII hostnames stay as UTF-8 bytes (see [extensions](../24-url-extensions.md)).

## Choosing and double-checking

1. **Double-encoding is the classic bug**: encoding an already-encoded value turns `%20` into `%2520` (the `%` itself escapes). Decode exactly as many times as you encoded, at trust boundaries only.
2. **`+` is not handled here.** The `+`-means-space rule belongs exclusively to form-urlencoded query parsing ([chapter 03](./03-query-parameters.md)); these helpers treat `+` as an ordinary character (safe in components, delimiter in URIs). Mixing the layers produces phantom spaces.
3. **Permissive decode ≠ valid.** Because malformed escapes pass through, `decodeURIComponent(x)` succeeding tells you nothing about `x`'s well-formedness. Validate before security decisions.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `url.encodeURIComponent` | `(s: string) => string` | Escape one component (everything except `A-Za-z0-9-_.!~*'()`) |
| `url.decodeURIComponent` | `(s: string) => string` | Decode `%HH`; malformed sequences left as-is |
| `url.encodeURI` | `(s: string) => string` | Escape a whole address; delimiters `;/?:@&=+$,#` survive |
| `url.decodeURI` | `(s: string) => string` | Decode `%HH`; malformed sequences left as-is |

## Recap

1. Percent-encoding spells unsafe UTF-8 bytes as `%HH`, one escape per byte.
2. Component pair for single values; URI pair for whole addresses. Wrong pair = double-escaped query values or destroyed URLs.
3. Decoding is permissive (malformed stays literal) — unlike ECMAScript's `URIError`.
4. `+` handling lives only in query-string parsing, never here.

Next: [The URL class](./02-the-url-class.md).
