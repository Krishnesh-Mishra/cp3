---
title: Query parameters
---
## Definition

The **query string** is the part of a URL after `?`: a list of `name=value` pairs joined by `&`, like `a=1&b=2&a=3`. It carries form data — search terms, page numbers, filters. Two facts define the whole chapter:

1. **Names may repeat.** `a=1&a=3` is legal and common ("tags" parameters). The structure is an ordered list of pairs, not a map — duplicates and order are preserved.
2. **Encoding is form-style.** Pairs follow the `application/x-www-form-urlencoded` rules: `+` means space when parsing (and encodes back to `+`), most other bytes become uppercase `%HH`, and an unreserved set of characters passes through untouched. This is *different* from the component encoding of chapter 01 — `+` handling lives here and only here.

`URLSearchParams` is the ordered pair-list editor: construct from a query string (or empty), then get/set/append/delete pairs and serialize back with `toString()`.

## Step 1: construct — empty or from text

```ts
import { URLSearchParams } from "std/url";

const empty = new URLSearchParams();            // no pairs
const sp = new URLSearchParams("a=1&b=2&a=3");  // three pairs, dup "a" kept
const q = new URLSearchParams("?x=hello+world"); // leading ? skipped; "hello world"
```

Parsing rules, step by step:

1. A leading `?` is skipped (so you can hand it `url.search` directly).
2. Parts split on `&`; each part splits at its **first** `=` into name/value. A part with no `=` yields the name with an **empty value**.
3. In names and values: `+` decodes to space *before* `%HH` decoding (so `%2B` still decodes to a literal `+`), and `%HH` escapes decode byte-wise.
4. Malformed `%HH` sequences parse as literal text (the same permissive stance as chapter 01).

Rules for building *from scratch* are just appends (Step 2) — there is no object-literal constructor.

## Step 2: the reading verbs — `get`, `getAll`, `has`, `entries`

```ts
const sp = new URLSearchParams("a=1&b=2&a=3");
sp.get("a");    // "1" — the FIRST value
sp.getAll("a"); // ["1", "3"] — every value, in order
sp.get("missing"); // undefined — never throws, never ""
sp.has("b");    // true
sp.entries();   // [["a", "1"], ["b", "2"], ["a", "3"]] — [name, value] tuples
```

Plain-words semantics:

- `get(name)` — first match or `undefined`. `undefined` (absence) is deliberately distinguishable from `""` (present with empty value, e.g. `?flag` or `?flag=`).
- `getAll(name)` — all values in order; empty array style consistency: a fresh `string[]` (empty when absent).
- `has(name)` — presence, any value including empty.
- `entries()` — the full ordered pair list as `[string, string][]` tuples. This is the lossless view: everything else is a projection of it.

## Step 3: the writing verbs — `append`, `set`, `delete`, `toString`

```ts
sp.append("c", "4");  // adds at the end, duplicates allowed
sp.set("a", "9");     // first "a" becomes 9, later "a" pairs are REMOVED
sp.delete("b");       // true — removes every "b" pair; returns whether anything was removed
sp.toString();        // "a=9&c=4"
```

1. **`append(name, value)`** — add one pair at the end. Order and duplicates preserved forever.
2. **`set(name, value)`** — replace the *first* occurrence's value and **drop all later duplicates**; appends if absent. Use `set` for "the one true value of this parameter".
3. **`delete(name)`** — remove *every* pair with that name; returns `boolean` (was anything removed?).
4. **`toString()`** — serialize as `name=value&...` with **no leading `?`**. Encoding: `A-Z a-z 0-9 * - . _` stay raw, space becomes `+`, **every other byte** becomes uppercase `%HH` (over the UTF-8 bytes).

Common pitfall: expecting `sp.set("a", ...)` to update all `a`s, or expecting `url.searchParams` edits to rewrite `url.href`. `set` collapses duplicates by design, and `URL` snapshots never rebind (see [chapter 02](./02-the-url-class.md)): to publish edited params into a URL string, serialize with `toString()` and build a new `URL` (or concatenate manually with the `?` you re-add yourself).

## Step 4: reach it from a URL

```ts
const u = new URL("https://example.com/s?term=cats&page=2");
u.searchParams.get("term"); // "cats"
```

`url.searchParams` is a handle parsed from the snapshot query at construction. It is *live as a handle* (its own mutations persist and are readable through it) but *not live-bound* to the URL text: `u.search` and `u.href` keep their construction-time values no matter what you do to the handle. This two-level honesty is deliberate — no hidden rewriting.

## Step 5: one combined example

```ts
import console from "std/console";
import { URL, URLSearchParams } from "std/url";

const sp = new URLSearchParams("?q=héllo+world&tag=a&tag=b&flag");
console.log(sp.get("q"));      // héllo world (+ decoded, %HH decoded)
console.log(sp.getAll("tag")); // ["a", "b"]
console.log(sp.has("flag"));   // true (present, empty value)
console.log(sp.get("flag"));   // "" — distinct from undefined above
sp.set("tag", "only");
sp.append("page", "2");
console.log(sp.toString());    // q=h%C3%A9llo+world&tag=only&flag=&page=2
console.log(sp.entries().length); // 4
```

Expected output:

```text
héllo world
["a", "b"] rendered as a list by the runtime printer
true

only
q=h%C3%A9llo+world&tag=only&flag=&page=2
4
```

(The `getAll` line shows the runtime's array rendering; the blank line after `true` is the empty-string value printing as nothing.)

## How it works underneath

`URLSearchParams` stores an ordered vector of (name, value) decoded string pairs. Parsing splits on `&`, splits each part at its first `=`, turns `+` into space, then percent-decodes (malformed escapes pass through literally) per component. `get`/`getAll`/`has` scan linearly preserving order; `set` rewrites the first hit and erases later duplicates; `delete` erases all hits and reports whether any existed; `toString` re-encodes with the form-urlencoded byte set (unreserved `A-Za-z0-9*-._`, space→`+`, everything else uppercase `%HH` over UTF-8 bytes) and joins `name=value` with `&`. A URL's `searchParams` handle is constructed from the snapshot query string once — nothing writes back.

## Pair-list thinking

1. **It is a list, not a map — every rule follows.** Order matters, duplicates matter, `entries()` is authoritative, and `get` is just "first projection". Code that needs map semantics should build its own map from `entries()` explicitly.
2. **Empty vs absent is information.** `?flag` and `?flag=` both yield present-with-`""`; a missing name yields `undefined` from `get`. Presence checks (`has`) and value checks (`get`) answer different questions — use the right one.
3. **`+` is context-bound.** Only here does `+` mean space; in paths and components it is literal text. Decoding a query value with `decodeURIComponent` instead of the params API silently turns `+` into a literal plus — a real-world bug class worth recognizing on sight.
4. **Serialization is canonical-ish, not identity.** `toString()` output may differ in spelling from the input string (case of `%HH`, `+` vs `%20`, ordering after edits) while representing the same pairs. Compare pair lists, not strings, when correctness matters.

## API summary

| Member | Signature | In one sentence |
| --- | --- | --- |
| `new URLSearchParams()` | `URLSearchParams(): URLSearchParams` | Empty pair list |
| `new URLSearchParams(query)` | `URLSearchParams(query: string): URLSearchParams` | Parse pairs; leading `?` skipped; no-`=` part → empty value |
| `append` | `append(name: string, value: string): undefined` | Add at end, duplicates allowed |
| `get` | `get(name: string): string \| undefined` | First value, or `undefined` when absent |
| `getAll` | `getAll(name: string): string[]` | Every value in order |
| `has` | `has(name: string): boolean` | Present at least once? |
| `set` | `set(name: string, value: string): undefined` | Replace first, drop later duplicates; append if absent |
| `delete` | `delete(name: string): boolean` | Remove all pairs; returns whether any removed |
| `toString` | `toString(): string` | Form-serialized pairs, no leading `?` |
| `entries` | `entries(): [string, string][]` | Ordered `[name, value]` tuples |

## Recap

1. Query data is an **ordered pair list** — duplicates and order preserved; `entries()` is the lossless view.
2. Parse: `?` skipped, split on `&` then first `=`, `+`→space, `%HH` decoded permissively.
3. `get` = first or `undefined` (≠ `""`); `getAll` = all; `has` = presence; `set` = replace-first-drop-rest; `append` = add; `delete` = remove all + report.
4. `toString()` form-encodes (space=`+`, unreserved set raw, rest uppercase `%HH`), no leading `?`.
5. `url.searchParams` edits never rewrite `url.href`/`url.search` — rebuild the `URL` to re-snapshot.

Next in the course: [Text encoding](../20-text.md) — the UTF-8 rules several chapters leaned on, taught properly. Or continue to [URL extensions](../24-url-extensions.md) for the deep corners.
