---
title: Splitting and Replacing Strings
---
## What this lesson covers

Two directions of text surgery: **`split`** turns one string into an **array** of pieces, and **`replace` / `replaceAll`** swap a found piece for new text. Both accept either fixed text or a regular expression (a **pattern**) as the search — and the rules differ just enough between the two forms that this lesson treats text-form and pattern-form side by side.

## The words in plain language

- A **separator** is the marker that split cuts at. Every occurrence ends one piece and begins the next. The separator itself is discarded.
- A **regular expression** (shortened to *regexp*) is a pattern for text: `/[0-9]+/` means "any run of digits". Patterns are written between slashes. Their full syntax lives in [Regular expressions](/standard-library/17-regular-expressions); here we only use them as search keys.
- **Literal** means "taken character for character". A literal search for `"a.c"` looks for the three characters `a`, `.`, `c` — the dot is just a dot.

## Splitting on fixed text: `split(separator)`

`split(text)` returns a `string[]` of the pieces between occurrences of the separator. If the separator never occurs, the result is a one-element array holding the whole string. If adjacent separators (or a separator at either edge) create an empty span, that empty piece is kept — this is how trailing fields survive.

```ts
import console from "std/console";

console.log("one,two,three".split(",").join("|")); // one|two|three
console.log("a,,b,".split(",").join("|")); // a||b| — empties kept, incl. the trailing one
console.log("nocommas".split(",").join("|")); // nocommas — one piece
console.log("".split(",").length); // 1 — one empty piece
```

### The empty separator: splitting into bytes

`split("")` is special: with no separator to cut at, it returns one piece **per byte** of the stored UTF-8 text. For English that is one piece per letter. For multibyte text the pieces are single raw bytes — usually *not* what "split into characters" means. To split into whole characters, walk the string with `for...of` and collect the code points (see [String Length and Indexing](/language/05-values-and-objects/strings/02-string-length-and-indexing)).

```ts
import console from "std/console";

console.log("abc".split("").join("-")); // a-b-c
console.log(`${"é".split("").length}`); // 2 — two bytes, not one letter!
```

## Splitting on a pattern: `split(regexp)`

With a `RegExp` separator, the pattern decides where to cut — runs of whitespace, digits, anything a pattern can describe.

```ts
import console from "std/console";

console.log("red   blue\tgreen".split(/\s+/).join(",")); // red,blue,green
console.log("a1b22c".split(/[0-9]+/).join("|")); // a|b|c
```

## Replacing fixed text: `replace(search, replacement)` and `replaceAll(search, replacement)`

- `replace` swaps the **first** occurrence only.
- `replaceAll` swaps **every** occurrence.
- The replacement is inserted **literally**: `$` has no special meaning (no `$1` group references, no `$$` escapes — unlike JavaScript).
- An **empty search string changes nothing** in CP3: both methods return the string unchanged (JavaScript would insert the replacement at every position — CP3 deliberately does not).
- If the search text is absent, the string is returned unchanged. The original string is never modified either way.

```ts
import console from "std/console";

const sentence = "cat and cat";
console.log(sentence.replace("cat", "dog")); // dog and cat — first only
console.log(sentence.replaceAll("cat", "dog")); // dog and dog — all
console.log(sentence.replace("bird", "dog")); // cat and cat — absent: unchanged
console.log(`[${"abc".replace("", "X")}]`); // [abc] — empty search: unchanged
console.log("price".replace("price", "$1 each")); // $1 each — $ is literal text
const original = "hello";
console.log(original.replaceAll("l", "L")); // heLLo
console.log(original); // hello — original untouched
```

## Replacing with a pattern

The search argument may be a `RegExp` instead of fixed text. Then:

- `replace(pattern, replacement)` with a **global** (`g`) pattern replaces every match; with a non-global pattern, the first match only.
- `replaceAll(pattern, replacement)` **requires** a global pattern. A non-global pattern passed to `replaceAll` is a run-time `TypeError` failure that stops the program (the same class of hard error as `matchAll` without `g`).

```ts
import console from "std/console";

console.log("a1b22c333".replace(/[0-9]+/g, "#")); // a#b#c#
console.log("a1b22c333".replace(/[0-9]+/, "#")); // a#b22c333 — first match only
console.log("hello world".replace(/\s/, "_")); // hello_world
```

## One combined example

```ts
import console from "std/console";

const line = "  Ada, 36, engineer  ";
const fields = line.trim().split(",");
console.log(`${fields.length}`); // 3
console.log(fields[0]); // Ada
console.log(fields[1].trim()); // 36
const shout = "go go go".replaceAll("go", "GO");
console.log(shout); // GO GO GO
console.log("one two  three".split(/\s+/).join("+")); // one+two+three
console.log("x".repeat(3).split("").join(".")); // x.x.x
```

## How it works underneath

- Fixed-text `replace` finds the first byte occurrence and splices: prefix + replacement + suffix, copied into a new string. `replaceAll` repeats that scan left to right, never re-scanning replacement text it has just inserted (so replacing `"a"` with `"aa"` terminates with each original `a` doubled, not an infinite growth).
- Regexp forms hand the scan to the regexp engine; the replacement is still inserted literally, byte for byte.
- `split` with fixed text scans for separator occurrences and copies the spans between them. Cost is proportional to the input size plus the total size of the pieces — unavoidable, since the pieces are new strings.

## Common pitfalls

1. `split("")` splits into **bytes**, not characters. `"é".split("").length` is `2`.
2. `replace` is first-only; `replaceAll` needs every occurrence — including the `g` flag when the search is a pattern.
3. `$` in a replacement is literal text in CP3. There are no group references.
4. An empty search string is a no-op, not an insertion point.
5. Empty pieces from `split` are preserved — count them when consuming fields.

## Splitting large inputs

Because `split` and the replace family allocate the pieces they return, splitting a very large text and then processing piece by piece keeps every piece alive at once. For big inputs, prefer streaming/line-based APIs from the standard library (see [Data and files](/language/14-buffers-and-binary-data)) and split only the chunk in hand.

## Recap

- `split(fixedText)` cuts at every occurrence, keeping empty pieces; `split("")` gives single bytes.
- `split(regexp)` cuts wherever the pattern matches.
- `replace` = first occurrence (or all, for a global pattern); `replaceAll` = every occurrence, literal `$`, empty search is a no-op; a non-global pattern in `replaceAll` is a hard TypeError.

Next lesson: [Concatenating and Converting Strings](/language/05-values-and-objects/strings/07-concatenating-and-converting-strings) — joining strings together, templates, and turning other values into text.
