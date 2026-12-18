---
title: Strings
---
## What this chapter covers

A **string** is text held in one value: `"Hello"` is a string of five letters. Strings are how programs hold names, messages, file contents, and everything written in words. This chapter teaches all of them in one place — writing strings and template literals, length and indexing, searching, slicing, case and whitespace, splitting and replacing, and building strings by concatenation and conversion.

Three ideas run through the whole chapter. Get these right and every string method becomes predictable:

1. **A string never changes in place.** A string value is fixed the moment it is created. Every operation that seems to "edit" it — trimming, replacing, upper-casing — actually builds a **new** string and leaves the original untouched. So `const clean = raw.trim()` gives you a cleaned copy; `raw` still has its spaces.
2. **There are two different numberings inside a string, and CP3 keeps them apart on purpose.** The *byte* numbering counts the UTF-8 bytes the text is stored as (for plain English letters, one byte per letter). The *code point* numbering counts whole characters as a human sees them, even when one character needs several bytes. `length` and `text[i]` use bytes; `charAt` and friends count code points. For English text the two numberings agree, which is why the difference often goes unnoticed until the first accented letter or emoji appears. Each lesson says which numbering its methods use, every time.
3. **Methods that look alike can answer differently at the edges.** `text[99]` on a string is a hard failure that stops the program; `text.charAt(99)` politely returns an empty string. Edge behaviour must not be assumed; each lesson states the edge behaviour next to the method.

```ts
import console from "std/console";

const greeting = "Hello";
console.log(greeting); // Hello
console.log(greeting.length); // 5 — five characters
```

## The complete string toolbox, verified against the compiler

Instance members: `length`, `charAt`, `at`, `charCodeAt`, `codePointAt`, `isWellFormed`, `toWellFormed`, `concat`, `startsWith`, `endsWith`, `includes`, `repeat`, `padStart`, `padEnd`, `toUpperCase`, `toLowerCase`, `toLocaleUpperCase`, `toLocaleLowerCase`, `trim`, `trimStart`, `trimEnd`, `indexOf`, `lastIndexOf`, `slice`, `substring`, `substr`, `replace`, `replaceAll`, `split`, `matchAll`, `search`, `match`. Statics on the `String` name: `String.fromCharCode(...)`, `String.fromCodePoint(...)`, `String.raw(...)`.

That is the whole surface. Familiar JavaScript methods that are **not** in CP3 include `text.normalize(...)` (there is no Unicode normalisation) and `text.localeCompare(...)`. If a method is not in the list above, the compiler will reject it — CP3 does not silently fall back to JavaScript behaviour.

## The map of this chapter

| Lesson | What it teaches |
| --- | --- |
| [Writing Strings and Template Literals](/language/05-values-and-objects/strings/01-writing-strings-and-template-literals) | Text as a kind: quoted literals, template literals with `${...}` holes, and the one encoding fact (UTF-8) that differs from JavaScript |
| [String Length and Indexing](/language/05-values-and-objects/strings/02-string-length-and-indexing) | `length`, `text[index]` (a byte number!), `charAt` / `at`, `charCodeAt`, `codePointAt`, and building text back with `String.fromCharCode` / `String.fromCodePoint` |
| [Searching Strings](/language/05-values-and-objects/strings/03-searching-strings) | `includes`, `startsWith`, `endsWith`, `indexOf`, `lastIndexOf`, `matchAll`, `search`, and `match` |
| [Slicing and Repeating Strings](/language/05-values-and-objects/strings/04-slicing-and-repeating-strings) | `slice`, `substring`, `substr`, `repeat`, `padStart`, `padEnd` |
| [String Case and Whitespace](/language/05-values-and-objects/strings/05-string-case-and-whitespace) | `trim`, `trimStart`, `trimEnd`, `toUpperCase`, `toLowerCase`, locale casing, `isWellFormed` / `toWellFormed` — and their ASCII-only limits |
| [Splitting and Replacing Strings](/language/05-values-and-objects/strings/06-splitting-and-replacing-strings) | `split`, `replace`, `replaceAll`, with plain text and with regular expressions |
| [Concatenating and Converting Strings](/language/05-values-and-objects/strings/07-concatenating-and-converting-strings) | Gluing strings with `+`, template literals, converting values to text with `String(value)` / `Boolean(value)`, and `String.raw` |

## Recap

- Strings are immutable: operations return new strings.
- Bytes ≠ characters for non-ASCII text; each lesson names its numbering.
- Edge behaviour differs per method (empty string vs `NaN` vs hard failure) — learn it per method, from the lessons.

Start here: [Writing Strings and Template Literals](/language/05-values-and-objects/strings/01-writing-strings-and-template-literals).
