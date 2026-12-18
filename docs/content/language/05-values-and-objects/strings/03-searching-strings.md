---
title: Searching Strings
---
## What this lesson covers

Searching answers three questions about text: *Does it contain this piece? Does it start or end with it? Where exactly is it?* The CP3 toolbox is `includes`, `startsWith`, `endsWith`, `indexOf`, and `lastIndexOf` — plus `matchAll` for pattern-based searching with regular expressions.

A **substring** is a piece of text contained inside a larger string. If `needle` is fully contained in `haystack`, we say the needle occurs *in* the haystack.

## Looking for a piece: `includes(search)`

`text.includes(part)` answers `true` if the exact byte sequence of `part` occurs anywhere in `text`, `false` otherwise. It takes just the search text — there is no start position argument in CP3.

```ts
import console from "std/console";

const sentence = "the quick brown fox";
console.log(`${sentence.includes("quick")}`); // true
console.log(`${sentence.includes("slow")}`); // false
console.log(`${sentence.includes("")}`); // true — the empty piece is everywhere
```

The search is literal: `includes` has no idea what a regular expression is. `"a.c"` looks for the three characters `a`, `.`, `c` — not "a, then any character, then c". For pattern searching, see `matchAll` at the end of this lesson.

## Edges: `startsWith(prefix)` and `endsWith(suffix)`

These answer whether the text **begins** or **ends** with the given piece. Together with `includes` they cover most "what kind of text is this?" checks: file extensions, command prefixes, sign-offs.

```ts
import console from "std/console";

const file = "report.final.cp3";
console.log(`${file.startsWith("report")}`); // true
console.log(`${file.endsWith(".cp3")}`); // true
console.log(`${file.endsWith(".tmp")}`); // false
const line = "  indented";
console.log(`${line.startsWith(" ")}`); // true — a leading space
console.log(`${line.startsWith("i")}`); // false
```

> **Common pitfall:** expecting a position argument, as in JavaScript's `startsWith(search, position)`. CP3's `startsWith`/`endsWith`/`includes` take **only** the search text. To search from a later point, slice the string first with `slice` (next lesson) — or use `indexOf` from a counted position in the way shown below.

## Finding the position: `indexOf(search)` and `lastIndexOf(search)`

`indexOf` returns the position of the **first** occurrence, or `-1` if there is none. `lastIndexOf` returns the position of the **last** occurrence, or `-1`.

One fact must be stated very carefully here, because older CP3 documentation got it wrong: the returned position counts **code points** (whole characters), *not* bytes. `indexOf` works out the byte position where the match starts, then counts how many whole characters come before it. For English text bytes and characters coincide, so the difference only shows with accented letters or emoji — but it is real, and it is verified here against the runtime.

```ts
import console from "std/console";

const text = "one two one";
console.log(`${text.indexOf("one")}`); // 0 — first occurrence
console.log(`${text.lastIndexOf("one")}`); // 8 — last occurrence
console.log(`${text.indexOf("three")}`); // -1 — absent

const accented = "ééx";
console.log(`${accented.indexOf("x")}`); // 2 — characters: é(0) é(1) x(2)
console.log(`${accented.length}`); // 5 — bytes: é(2) + é(2) + x(1)
```

The second example is the proof: `x` sits at byte position `4` but **character position `2`**, and `indexOf` answers `2`. So an `indexOf` result is always a valid input for `charAt`/`codePointAt`, but it is *not* a valid byte index for `text[i]` or `slice` when multibyte characters precede the match. (Search results line up with `slice` only for pure-ASCII text.)

## `indexOf` and `lastIndexOf` also accept an optional second argument — a **code-point** position to start searching from: `text.indexOf("one", 4)` finds the first `"one"` at or after character 4. (By contrast, `includes`/`startsWith`/`endsWith` take no position argument in CP3, as shown above.)

## `match` and `search`: pattern searching with regular expressions

Two more finders work with **regular expressions** (patterns in `/…/flags` literals, taught with patterns in the standard library's [Regular Expressions](/standard-library/17-regular-expressions) chapter):

- `text.search(pattern)` — the **code-point index** of the first match, or `-1` when nothing matches.
- `text.match(pattern)` — the **whole matches** as a `string[]`, or `null` when nothing matches. With the global flag (`/…/g`) it returns every match (capture groups are *not* included — whole matches only); without `g` it returns just the first match as a one-element list.

```ts
import console from "std/console";

const text = "a1 b2 a3";
console.log(`${text.search(/\d/)}`); // 1 — first digit at code point 1
console.log(`${text.search(/z/)}`);   // -1 — no match
const digits = text.match(/\d/g);
console.log(`${digits === null ? "none" : digits.join(",")}`); // 1,2,3
console.log(`${"abc".match(/x/) === null}`); // true — no match is null
```

`matchAll` (below) is the richer sibling: it returns every match with its capture groups and positions as an eager list of rows, and requires the global flag. Reach for `match` when whole matches are all you need, and for `search` when only the position matters.

## One combined example

```ts
import console from "std/console";

const path = "src/index.cp3";
console.log(`${path.startsWith("src/")}`); // true
console.log(`${path.endsWith(".cp3")}`); // true
console.log(`${path.includes("dex")}`); // true
console.log(`${path.indexOf("index")}`); // 4
console.log(`${path.lastIndexOf("p")}`); // 10
console.log(`${path.indexOf("missing")}`); // -1
console.log(`${"abcabc".lastIndexOf("abc")}`); // 3
console.log(`${"".includes("x")}`); // false
console.log(`${"".indexOf("x")}`); // -1
```

## Pattern searching: `matchAll(regexp)`

Sometimes the piece you want is described by a *pattern* rather than fixed text — "any run of digits", for example. A **regular expression** (shortened to *regexp*) is such a pattern, written between slashes: `/[0-9]+/g` means "one or more digits, repeating everywhere" (the trailing `g` is the **global** flag, meaning "find all").

`text.matchAll(regexp)` returns **every** match as an array of arrays of strings: one inner array per match, holding `[wholeMatch, group1, group2, …]` — the same shape a single pattern match produces. Three CP3-specific rules:

1. The pattern **must have the `g` flag**. A non-global pattern is a hard `TypeError` that prints an error and exits the program — it is not catchable. CP3 returns a ready-made array instead of JavaScript's lazy iterator, because there is no lazy iterator to hand back.
2. The scan stops after the first **empty** match (a pattern that can match zero characters), because the engine cannot step past it.
3. A shared global pattern's position is not disturbed: the scan works on a fresh clone.

```ts
import console from "std/console";

const matches = "a12b34".matchAll(/[0-9]+/g);
console.log(`${matches.length}`); // 2
console.log(matches[0][0]); // 12
console.log(matches[1][0]); // 34
```

Pattern syntax, flags, and capture rules are covered in depth in [Regular expressions](/standard-library/17-regular-expressions). The takeaway here: fixed text → `includes`/`indexOf`; pattern → `matchAll` with a `g` flag.

## How searching works underneath

- `includes`/`startsWith`/`endsWith` compare byte sequences directly — they neither tokenise the text nor interpret locale rules, and a plain search string is never treated as a pattern.
- `indexOf`/`lastIndexOf` locate the match by bytes, then convert the byte position into a character (code point) count by counting character-start bytes before it. That conversion is the whole reason the answer is a code-point position.
- `matchAll` runs the regexp engine repeatedly; each result is copied into ordinary strings immediately.

## Common pitfalls

1. No position argument on string `includes`/`startsWith`/`endsWith` in CP3 — slice first if you need one.
2. `indexOf` answers in **characters**, not bytes. Do not feed it to `slice` on multibyte text expecting byte positions.
3. `matchAll` without the `g` flag stops the program with a TypeError — always write the `g`.
4. A plain search string is literal text, never a pattern. `.` means a dot.

## Search results and byte APIs

Byte-oriented operations (`text[i]`, `slice`, `substring`, `split` with an empty separator) and character-oriented ones (`charAt`, `indexOf` results) meet only for ASCII. Code that mixes the two families on multibyte text must convert explicitly — typically by walking with `for...of` and counting code points yourself (see [String Length and Indexing](/language/05-values-and-objects/strings/02-string-length-and-indexing)).

## Recap

- `includes` / `startsWith` / `endsWith` answer yes/no about fixed text.
- `indexOf` / `lastIndexOf` answer *where* (first/last), in code-point positions, with `-1` for "absent".
- `matchAll(globalRegexp)` returns every pattern match as nested string arrays; a non-global pattern is a hard error.

Next lesson: [Slicing and Repeating Strings](/language/05-values-and-objects/strings/04-slicing-and-repeating-strings) — cutting pieces out of text, and building text by repetition and padding.
