---
title: String Case and Whitespace
---
## What this lesson covers

Five methods are covered here: `trim`, `trimStart`, and `trimEnd` remove surrounding **whitespace** (spaces and similar invisible characters); `toUpperCase` and `toLowerCase` change letter case. Each returns a new string. The **limits** of these methods are part of their definition: CP3 operates on plain ASCII in this area, and this page states exactly what that does and does not cover.

## The words in plain language

- **Whitespace** means invisible spacing characters: the space bar, tab, line breaks, and their relatives. Data arriving from files, terminals, and networks is full of it, usually by accident.
- **Trimming** means removing whitespace from the ends of a string — never from the middle.
- **Case** means whether a letter is capital (`A`) or small (`a`). *Uppercase* is the capital form; *lowercase* is the small form.
- **ASCII** is the original 7-bit character set: English letters, digits, and punctuation, codes `0`–`127`. Everything beyond that (accented letters, Greek, emoji) is *non-ASCII* and gets special treatment — or rather, no treatment — below.

## Removing ends: `trim`, `trimStart`, `trimEnd`

- `trim()` removes whitespace from **both** ends.
- `trimStart()` removes it from the front only.
- `trimEnd()` removes it from the back only.

The recognised whitespace set is exactly six ASCII characters: space ` `, tab `\t`, line feed `\n`, vertical tab `\v`, form feed `\f`, and carriage return `\r`. Nothing else is trimmed — in particular, non-breaking spaces and other Unicode spaces are **kept**.

```ts
import console from "std/console";

const padded = "  hello world  ";
console.log(`[${padded.trim()}]`); // [hello world]
console.log(`[${padded.trimStart()}]`); // [hello world  ]
console.log(`[${padded.trimEnd()}]`); // [  hello world]
console.log(`[${"a b".trim()}]`); // [a b] — inside spaces untouched
console.log(`[${"\t\nx\r\n".trim()}]`); // [x] — tab/newline/CR all trimmed
console.log(`[${"  ".trim()}]`); // [] — an all-whitespace string becomes empty
```

The classic use is cleaning user input — a name typed with a trailing space, a line read from a file that still carries its line ending:

```ts
import console from "std/console";

const typed = "  Ada  ";
const name = typed.trim();
console.log(name === "Ada"); // true — now safe to compare or store
```

## Changing case: `toUpperCase()` and `toLowerCase()`

These map **ASCII letters only**: `a`–`z` become `A`–`Z` and back. Every other byte — digits, punctuation, and **all bytes of non-ASCII characters** — passes through unchanged. There is no locale awareness (the Turkish dotted-I problem does not exist here) and no Unicode case folding.

```ts
import console from "std/console";

console.log("Hello, World 123".toUpperCase()); // HELLO, WORLD 123
console.log("Hello, World 123".toLowerCase()); // hello, world 123
console.log("héllo".toUpperCase()); // HéLLO — é is untouched (not ASCII)
console.log("ß".toUpperCase()); // ß — unchanged, not "SS"
```

> **Common pitfall — ASCII case mapping must not be used to normalise identifiers from the wider world.** `"İ".toLowerCase()` (Turkish capital I with dot) stays `"İ"` in CP3, while a Unicode-aware system would change it. For protocol tokens you control (HTTP methods, config keys), ASCII mapping is exactly right and fully predictable. For user-visible international text, case-insensitive comparison needs a real Unicode library — CP3 does not pretend otherwise.

## One combined example

```ts
import console from "std/console";

const raw = "  Mixed Case Input  ";
console.log(`[${raw.trim()}]`); // [Mixed Case Input]
console.log(raw.trim().toLowerCase()); // mixed case input
console.log(raw.trimStart().toUpperCase()); // MIXED CASE INPUT   (trailing spaces kept)
console.log(`${"  x".trim().length}`); // 1
console.log(`[${"no spaces".trim()}]`); // [no spaces]
```

## Why the originals never change

```ts
import console from "std/console";

const raw = "  CP3  ";
const cleaned = raw.trim();
console.log(`[${raw}]`); // [  CP3  ] — still padded
console.log(`[${cleaned}]`); // [CP3]
```

Strings are immutable. `trim()` builds a new string; the cleaned value is available only through the result, which must be retained. `raw.trim();` on its own line does nothing observable — a common bug.

## Locale casing: `toLocaleUpperCase` / `toLocaleLowerCase`

`toLocaleUpperCase(locale?)` and `toLocaleLowerCase(locale?)` take an optional locale string (`"en"`, `"en-US"`, `"de"`, …). In CP3 the casing itself is the same ASCII-only operation as `toUpperCase`/`toLowerCase` — non-ASCII bytes pass through unchanged — so the locale argument is accepted for compatibility without changing the result:

```ts
import console from "std/console";

console.log("Hello".toLocaleUpperCase());     // HELLO
console.log("Hello".toLocaleLowerCase("de")); // hello
```

## Well-formed UTF-8: `isWellFormed` / `toWellFormed`

Text built byte-by-byte (for example with `String.fromCharCode`, which stores raw bytes) can hold byte sequences that are not valid UTF-8. Two methods deal with that:

- `text.isWellFormed()` — `true` when every byte sequence is valid UTF-8, `false` otherwise.
- `text.toWellFormed()` — the same text with each ill-formed sequence replaced by the replacement character `�`, so the result is always well-formed.

```ts
import console from "std/console";

console.log("hello".isWellFormed()); // true
const raw = String.fromCharCode(0xFF); // one raw byte, not valid UTF-8 alone
console.log(raw.isWellFormed());     // false
console.log(raw.toWellFormed().isWellFormed()); // true — replacement applied
```

## How it works underneath

- Trimming scans from the relevant end while bytes belong to the six-character ASCII whitespace set, then copies the surviving range. Cost is a single pass.
- Case mapping rewrites ASCII letter bytes in a copy; bytes at or above `128` can never match the `a`–`z`/`A`–`Z` ranges, so UTF-8 sequences pass through bit-for-bit. The implementation processes eight bytes at a time with branch-free range masks purely for speed; the observable behaviour is exactly "ASCII letters flip case".
- There is deliberately no Unicode whitespace table or case table: those would require a large data table (ICU) that CP3's standard-only runtime does not carry.

## Trimming and non-breaking spaces

`trim` recognises *bytes*, so a UTF-8 non-breaking space (bytes `194, 160`) is not trimmed even though it looks blank. If inputs from the outside world may contain Unicode spaces, strip or normalise them at the system boundary with an explicit scan — do not expect `trim` to grow smarter.

## Recap

1. `trim` / `trimStart` / `trimEnd` remove the six ASCII whitespace characters from the ends; the middle is never touched.
2. `toUpperCase` / `toLowerCase` flip ASCII letters only; non-ASCII characters pass through unchanged.
3. All five return new strings — keep the result, the original is unchanged.

Next lesson: [Splitting and Replacing Strings](/language/05-values-and-objects/strings/06-splitting-and-replacing-strings) — turning one string into an array of pieces, and swapping pieces of text in and out.
