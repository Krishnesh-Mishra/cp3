---
title: String Length and Indexing
---
## What this lesson covers

This lesson covers the point where CP3 strings have two numberings, and three different operations use them in three different ways. At the end of the lesson, the behaviour of `text.length`, `text[i]`, `text.charAt(i)`, `text.charCodeAt(i)`, and `text.codePointAt(i)` is defined precisely, including the result of each operation when the requested position does not exist.

## Starting from zero: characters, bytes, and indexes

A string such as `"Hello"` is a row of **characters** (letters). Each character has a position. Positions are called **indexes**, and counting starts at `0`:

```
"H  e  l  l  o"
 0  1  2  3  4     ← character indexes (what charAt counts)
```

So in `"Hello"`, `H` is at index `0`, `e` at index `1`, the last `o` at index `4`, and there are `5` characters. This is the numbering a human expects.

But a computer stores text as **bytes** — small numbers, each from `0` to `255`. CP3 stores text in a format called **UTF-8**. In UTF-8:

- Plain English letters (`A`–`Z`, `a`–`z`, digits, punctuation) take exactly **one byte** each. For `"Hello"`, bytes and characters line up perfectly: byte `72` is `H`, byte `101` is `e`, and so on.
- Accented letters take **two or more bytes**. The letter `é` is stored as the two bytes `195, 169`.
- Emoji take **four bytes** each. `😀` is stored as `240, 159, 152, 128` — one character, four bytes.

A single Unicode character like this is called a **code point** — one complete character, however many bytes it needs. ("Unicode" is the worldwide character table; a code point is one entry in it. The letter `é` is code point `233`, the emoji `😀` is code point `128512`.)

That gives us the two numberings:

| Numbering | Counts | `"Hello"` | `"hé😀"` |
| --- | --- | --- | --- |
| **Byte positions** | UTF-8 storage bytes | 5 (`72,101,108,108,111`) | 7 (`104, 195,169, 240,159,152,128`) |
| **Code point positions** | whole characters | 5 (`H e l l o`) | 3 (`h`, `é`, `😀`) |

For English-only text they are identical, which is exactly why the difference surprises people later. Keep this table in mind; every method below says which numbering it uses.

## `text.length` — the byte count

`length` reports the number of **bytes**, not characters:

```ts
import console from "std/console";

const word = "Hello";
console.log(word.length); // 5 — five bytes, five characters
const mixed = "hé😀";
console.log(mixed.length); // 7 — h(1) + é(2) + 😀(4) = 7 bytes, but only 3 characters
```

> **Common pitfall:** using `length` to loop over "characters" with `charAt`. `charAt` counts code points, so on `"hé😀"` a `length`-bounded loop asks `charAt(3)`, `charAt(4)`, … `charAt(6)` — all past the last character. For character-by-character work, loop with `for...of`, which visits each code point exactly once (see [Iterating text](#iterating-text) below).

## `text[index]` — one byte, as a number

Indexing a string with brackets does **not** give you a character. It gives you the **byte at that byte position, as a number** (0–255). It is the byte-oriented operation:

```ts
import console from "std/console";

const word = "Hello";
console.log(word[0]); // 72 — the byte for 'H'
console.log(word[1]); // 101 — the byte for 'e'
const mixed = "hé😀";
console.log(mixed[1]); // 195 — first byte of é (not the letter!)
console.log(mixed[2]); // 169 — second byte of é
```

The sharpest edge case in this chapter is the following: if the byte position does not exist, `text[index]` is a **hard failure**. The program prints `cp3: RangeError: String index out of range` to the error output and exits. It is **not** a catchable error; a `try` block cannot intercept it. (Contrast with arrays, where the same mistake throws a catchable Error — see [Creating and Indexing Arrays](/language/05-values-and-objects/arrays/02-creating-and-indexing-arrays).)

```ts
import console from "std/console";

const word = "Hello";
// word[5] would print: cp3: RangeError: String index out of range — and stop.
// word[-1]  would do the same. A fractional index such as word[1.5] too.
console.log(word[4]); // 111 — safe: the last byte
```

Use `text[i]` only when you truly mean "raw byte number", for example when following a binary format defined in bytes. For text, use `charAt`.

## `charAt(index)` and `at(index)` — one whole character, safely

`charAt` counts **code points** and returns the whole character as a one-character string. `at` reads the same way, except that a **negative** index counts back from the last character (D99), exactly like array `at`. Past the end (or before the start), both return the **empty string** `""` — no error, ever:

```ts
import console from "std/console";

const word = "Hello";
console.log(word.charAt(0)); // H
console.log(word.charAt(4)); // o
console.log(word.charAt(5)); // (empty string) — past the end
console.log(word.at(1)); // e — at() reads like charAt() for positive indexes
console.log(word.at(-1)); // o — negative counts from the end (D99)
const mixed = "hé😀";
console.log(mixed.charAt(1)); // é — one whole character, two bytes inside
console.log(mixed.charAt(2)); // 😀 — the emoji, intact
```

> **Two common pitfalls:**
> 1. `word.at(-1)` **is** "the last character" (D99), exactly like array `at(-1)`. But `charAt(-1)` still returns `""` (plain JavaScript `charAt` semantics) — the from-the-end rule belongs to `at`, not to `charAt`.
> 2. `charAt` indexes are code points but the "past the end" check still feels byte-flavoured internally; the safe rule is: `charAt(i)` returns a whole character for `0 ≤ i < (number of characters)`, else `""`.

## `charCodeAt(index)` — the byte number, or `NaN`

`charCodeAt` is the method form of `text[index]`: it returns the **byte at a byte position** as a number. The difference is the failure behaviour: instead of stopping the program, it returns **`NaN`** ("not a number" — the standard "no sensible numeric answer" value) when the position is missing, negative, non-finite, or fractional:

```ts
import console from "std/console";

const word = "Hello";
console.log(word.charCodeAt(0)); // 72 — same byte as word[0]
console.log(word.charCodeAt(1)); // 101
console.log(`${word.charCodeAt(5)}`); // NaN — past the end
console.log(`${word.charCodeAt(-1)}`); // NaN
console.log(`${word.charCodeAt(1.5)}`); // NaN — fractional
```

## `codePointAt(index)` — the character's Unicode number, or `NaN`

`codePointAt` counts **code points** (like `charAt`) but returns the character's **Unicode number** instead of the character itself: `H` is `72`, `é` is `233`, `😀` is `128512`. Past the end, negative, or fractional positions return `NaN`:

```ts
import console from "std/console";

const mixed = "hé😀";
console.log(mixed.codePointAt(0)); // 104 — 'h'
console.log(mixed.codePointAt(1)); // 233 — 'é'
console.log(mixed.codePointAt(2)); // 128512 — '😀'
console.log(`${mixed.codePointAt(3)}`); // NaN — only 3 characters
```

This differs from JavaScript's `codePointAt`: JavaScript counts UTF-16 code units (an emoji counts as 2 there), while CP3 counts UTF-8 code points (an emoji counts as 1). Do not carry JavaScript intuitions across.

## One combined example: everything on `"Hello"`, then on mixed text

```ts
import console from "std/console";

const s = "Hello";
console.log(`${s.length}`); // 5
console.log(s[0]); // 72
console.log(s.charAt(0)); // H
console.log(s.at(4)); // o
console.log(s.charCodeAt(1)); // 101
console.log(s.codePointAt(1)); // 101 (for ASCII, byte = character = code point)
console.log(`[${s.charAt(9)}]`); // [] — empty string, no error
console.log(`${s.charCodeAt(9)}`); // NaN
console.log(`${s.codePointAt(9)}`); // NaN

const m = "hé😀";
console.log(`${m.length}`); // 7 bytes
console.log(m.charAt(2)); // 😀 — third character
console.log(`${m[2]}`); // 169 — second byte of é, a bare f64
console.log(`${m.codePointAt(2)}`); // 128512
```

Keep the first block in memory: for plain ASCII, `s[i]`, `charCodeAt(i)` agree (both the byte number), and `charAt`/`at` give the letter. The second block shows where they split.

## Building characters back from numbers

The inverse operations live on the `String` name (they are not instance methods):

- `String.fromCharCode(...codes)` builds a string from **byte** numbers: each code is cut down to one byte (modulo 256) and appended raw. It is the inverse of `charCodeAt`/`text[i]`. No arguments gives `""`.
- `String.fromCodePoint(...codes)` builds a string from **Unicode numbers**: each code is encoded as UTF-8 bytes. It is the inverse of `codePointAt`. Fractional codes are truncated. A code outside `0..0x10FFFF`, or a surrogate value (`0xD800`–`0xDFFF`, which UTF-8 cannot represent), is a **hard `RangeError`** that prints `cp3: RangeError: ...` and exits — not catchable. No arguments gives `""`.

```ts
import console from "std/console";

console.log(String.fromCharCode(72, 105)); // Hi — byte 72 = 'H', 105 = 'i'
console.log("hé😀".codePointAt(1)); // 233
console.log(String.fromCodePoint(233)); // é
console.log(String.fromCodePoint(0x1F600)); // 😀
console.log(`[${String.fromCharCode()}]`); // []
```

> Honest note: `fromCharCode(233)` appends the single raw byte `233`, which by itself is not valid UTF-8 text for `é` (é needs its two bytes, `195` then `169`). `fromCodePoint` is used when the intended value is the character with a given Unicode number; `fromCharCode` is used only when raw bytes are intended.

## Iterating text

`for...of` over a string visits each **code point** exactly once, in order — the safe way to walk characters without counting bytes:

```ts
import console from "std/console";

const word = "A😀B";
for (const ch of word) {
  console.log(ch);
}
// A
// 😀
// B
```

This is *not* grapheme-aware: a letter followed by a combining accent mark is two code points, and CP3 does not glue them together or normalise them. Most everyday text work never notices; text-processing at Unicode depth needs a dedicated library decision, not a different loop.

## Summary table: which numbering, which failure

| Operation | Counts | Returns when present | When absent / invalid |
| --- | --- | --- | --- |
| `text.length` | bytes | the byte count | — |
| `text[i]` | bytes | the byte number (0–255) | **hard RangeError, program exits** |
| `charAt(i)` | code points | the whole character | `""` (empty string) |
| `at(i)` | code points (negative from end) | the whole character | `""` (empty string) |
| `charCodeAt(i)` | bytes | the byte number | `NaN` |
| `codePointAt(i)` | code points | the Unicode number | `NaN` |

## Recap

1. `length` = bytes. `text[i]` and `charCodeAt` = bytes. `charAt`, `at`, `codePointAt`, and `for...of` = whole characters (code points).
2. `text[i]` out of range stops the program (uncatchable). `charAt` out of range returns `""`. `charCodeAt`/`codePointAt` return `NaN`.
3. String `at(-1)` **is** "last character" (D99); `charAt(-1)` returns `""`.
4. `String.fromCharCode` rebuilds bytes; `String.fromCodePoint` rebuilds characters, and rejects invalid Unicode numbers with a hard RangeError.

Next lesson: [Searching Strings](/language/05-values-and-objects/strings/03-searching-strings) — asking whether text contains a pattern, and where it sits.
