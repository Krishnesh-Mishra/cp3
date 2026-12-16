---
title: "Text (strings)"
---
A **string** is a line of text held in one value: `"Hello"` is a string of five letters. Strings are how programs hold names, messages, file contents, and everything written in words.

```ts
import console from "std/console";

const greeting = "Hello";
console.log(greeting); // Hello
console.log(greeting.length); // 5 — five characters
```

Three ideas run through this whole chapter. Get these right and every string method becomes predictable:

1. **A string never changes in place.** A string value is fixed the moment it is created. Every operation that seems to "edit" it — trimming, replacing, upper-casing — actually builds a **new** string and leaves the original untouched. So `const clean = raw.trim()` gives you a cleaned copy; `raw` still has its spaces.
2. **There are two different numberings inside a string, and CP3 keeps them apart on purpose.** The *byte* numbering counts the UTF-8 bytes the text is stored as (for plain English letters, one byte per letter). The *code point* numbering counts whole characters as a human sees them, even when one character needs several bytes. `length` and `text[i]` use bytes; `charAt` and friends count code points. For English text the two numberings agree, which is why the difference often goes unnoticed until the first accented letter or emoji appears. Each lesson says which numbering its methods use, every time.
3. **Methods that look alike can answer differently at the edges.** `text[99]` on a string is a hard failure that stops the program; `text.charAt(99)` politely returns an empty string. Edge behaviour must not be assumed; each lesson states the edge behaviour next to the method.

## The map of this chapter

| Lesson | What it teaches |
| --- | --- |
| [Length and indexing](./01-length-and-indexing.md) | `length`, `text[index]` (a byte number!), `charAt` / `at`, `charCodeAt`, `codePointAt`, and building text back with `String.fromCharCode` / `String.fromCodePoint` |
| [Searching](./02-searching.md) | `includes`, `startsWith`, `endsWith`, `indexOf`, `lastIndexOf`, and `matchAll` |
| [Slicing and repeating](./03-slicing-and-repeating.md) | `slice`, `substring`, `repeat`, `padStart`, `padEnd` |
| [Case and whitespace](./04-case-and-whitespace.md) | `trim`, `trimStart`, `trimEnd`, `toUpperCase`, `toLowerCase` — and their ASCII-only limits |
| [Splitting and replacing](./05-splitting-and-replacing.md) | `split`, `replace`, `replaceAll`, with plain text and with regular expressions |
| [Concatenation and conversion](./06-concatenation-and-conversion.md) | Gluing strings with `+`, template literals, converting values to text explicitly, and `String.raw` |

## The complete string toolbox, verified against the compiler

Instance methods: `length`, `charAt`, `at`, `charCodeAt`, `codePointAt`, `includes`, `startsWith`, `endsWith`, `indexOf`, `lastIndexOf`, `slice`, `substring`, `repeat`, `padStart`, `padEnd`, `trim`, `trimStart`, `trimEnd`, `toUpperCase`, `toLowerCase`, `replace`, `replaceAll`, `split`, `matchAll`. Statics on the `String` name: `String.fromCharCode(...)`, `String.fromCodePoint(...)`, `String.raw(...)`.

That is the whole surface. Familiar JavaScript methods that are **not** in CP3 include `text.concat(...)` (use `+` or a template), `text.normalize(...)` (there is no Unicode normalisation), `text.localeCompare(...)`, `text.search(...)`, and string `match(...)` (use `matchAll` with a global pattern). If a method is not in the list above, the compiler will reject it — CP3 does not silently fall back to JavaScript behaviour.

## Recap

- Strings are immutable: operations return new strings.
- Bytes ≠ characters for non-ASCII text; each lesson names its numbering.
- Edge behaviour differs per method (empty string vs `NaN` vs hard failure) — learn it per method, from the lessons.

Start here: [Length and indexing](./01-length-and-indexing.md).
