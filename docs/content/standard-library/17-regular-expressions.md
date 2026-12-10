---
title: Regular expressions
---
## Definition

Imagine you are searching a haystack, but instead of looking for one exact straw, you describe *the shape* of what you want: "three digits, a dash, then letters". Anything matching that shape is a hit. A **regular expression** (shortened everywhere to **regex**) is exactly that: a written *shape-description* for text, which the computer then matches against real text.

Shapes are built from small pieces you combine, like LEGO:

- `abc` — the literal letters a, b, c in a row.
- `\d` — a digit (0–9). Think "d for digit".
- `\w` — a "word character": letter, digit, or underscore.
- `\s` — whitespace: space, tab, newline.
- `[0-9]` — any *one* character from a set: here, a digit, written as a range.
- `+` after a piece — "one or more of these".
- `*` after a piece — "zero or more".
- `( ... )` — a **capture group**: "remember this part specially" (you will read it back by number).
- `^` and `$` — the start and end of the text (or line, with the `m` flag).

So `/(\d+)-(\w+)/` reads, in plain words: "one or more digits, then a dash, then one or more word characters — capture both chunks".

In CP3, a regex is written **directly in your code** between slashes — a **literal** — with optional **flags** (single-letter switches) after the closing slash:

```ts
const word = /cp3/i;    // the letters c-p-3, case-insensitively ("CP3" also matches)
const digits = /[0-9]+/g; // one or more digits, globally
```

No import exists for this — regexes are a core language literal, not a `std/...` module. The engine underneath is PCRE2 (a battle-tested C library), and after about 32 match attempts on one pattern the runtime may switch to a JIT-compiled (just-in-time optimized) matcher. Both paths follow identical CP3 rules below; the switch is invisible to your code.

## Step 1: writing a literal safely

1. Between the slashes goes the pattern. **Escape** a literal `/` inside the pattern as `\/`.
2. After the closing slash go flags (Step 2). The lexer validates pattern/flag form immediately: unknown or duplicate flags are errors at compile time.
3. The runtime then compiles the pattern for execution. A pattern can pass the lexer's checks yet still be rejected by the engine — preserve the diagnostic when reporting such a case; it names the pattern problem precisely.

Common pitfall: carelessly writing `/` inside patterns meant for paths or dates — `//home//` starts parsing as flags. Escape it.

## Step 2: the flags (switches after the slash)

A **flag** is a one-letter mode switch. The supported set, and what each does in plain words:

| Flag | Plain-words meaning |
| --- | --- |
| `g` | **Global**: find *every* match, not just the first; `test`/`exec` remember where they left off (Step 4) |
| `i` | **Insensitive**: case does not matter (`/cp3/i` matches `CP3`) |
| `m` | **Multiline**: `^`/`$` mean start/end of *each line*, not just of the whole text |
| `s` | **DotAll**: `.` also matches newline characters (normally `.` skips line breaks) |
| `u` | **UTF mode** in the PCRE2 backend |
| `v` | Accepted; treated as UTF mode in the current runtime |
| `y` | **Sticky**: the match must start *exactly* at the remembered position — no searching ahead |
| `d` | Accepted, but match indices are not exposed (no effect you can observe) |

The `flags` property reports the flags in canonical order; the documented set is `dgimsuvy`. Use only these — the host engine's full option menu is deliberately not exposed, and unsupported flags are rejected.

## Step 3: the two questions — `test` and `exec`/`match`

Every regex value answers two families of questions. The closed instance surface is small:

| Member | Type | Plain-words answer |
| --- | --- | --- |
| `test(subject)` | `(string) => boolean` | "Does it match *anywhere* in this text?" |
| `exec(subject)` | `(string) => string[]` | "Give me the next match, with its captured groups" |
| `match(subject)` | `(string) => string[]` | Matching strings in CP3's result shape (Step 5) |
| `source` | `string` | The pattern text itself |
| `flags` | `string` | The canonical flag string |

A regex can also be printed as `/source/flags`. Anything beyond this table is a compile-time member error — the surface is closed.

### `test(subject)` — the yes/no question

```ts
/^\d+$/.test("12345"); // true — the whole text is digits
/^\d+$/.test("12a45"); // false
```

Use `^...$` anchors when you mean "the *whole* text has this shape", not "a piece of it does". Forgetting anchors is the classic regex error: `/\d+/.test("abc123xyz")` is `true`, because a matching *piece* exists.

### `exec(subject)` — the detailed answer

`exec` returns one match per call as a `string[]` with a fixed layout:

- Element 0: the **whole match**.
- Elements 1, 2, …: the **capture groups**, in left-to-right order of their opening parentheses.

```ts
const parts = /(\d+)-(\w+)/.exec("42-cp3");
// parts[0] is "42-cp3" — the whole match
// parts[1] is "42"     — first capture group
// parts[2] is "cp3"    — second capture group
```

Step by step: the engine scans for the shape; when it finds one, it fills element 0 with everything consumed and each parenthesized slot with what its group swallowed. A group that did not participate in this match (e.g. inside an unmatched optional branch) appears as an **empty string**, not `undefined` — CP3 differs from JavaScript here, and code assuming `undefined` will misbehave quietly.

## Step 4: stateful matching — `g` and `y` remember their place

This is the subtlest idea in the chapter, so take it slowly.

A plain regex (no `g`, no `y`) is stateless: every `test`/`exec` starts scanning from the beginning.

Add `g` (global) and the regex object quietly remembers a **cursor**: the position after the last match. Each `exec` resumes from the cursor, finds the next match, and advances. Repeated calls walk through the text like a finger down a list. Add `y` (sticky) and it resumes from the cursor too, but *insists* the next match starts exactly there — scanning ahead to find a match is forbidden.

Three consequences to note:

1. **Copies share the cursor.** Assigning a regex to another variable copies the *reference to the same object*, cursor included. Two variables, one walking finger. A *fresh literal* in source code, evaluated again, creates a fresh object with a fresh cursor.
2. **The cursor is not readable or writable.** CP3 does not expose `lastIndex` as a property, even though the engine keeps the state internally. You cannot set "start from position 17". The walk is driven purely by successive calls.
3. **Failure resets the walk.** When an `exec`/`test` finds no further match, the result is empty (Step 5) and the cursor resets to the start (for `g`, per the tested behavior). So the loop "call until empty" terminates cleanly and the regex is reusable afterward — but a mid-walk `test` on the same object *steals your place*. Never share a stateful regex between two jobs.

The loop idiom, which is the whole point of `g`:

```ts
const digits = /\d+/g;
let hit = digits.exec("a12b345c6"); // "12"      (cursor now past it)
hit = digits.exec("a12b345c6");     // "345"
hit = digits.exec("a12b345c6");     // "6"
hit = digits.exec("a12b345c6");     // [] — no more; cursor reset
```

With `y`, `/\d+/y` on `"12ab34"` matches `12` first, then the next call must match digits *immediately* at the cursor — the `a` there makes it fail (empty result, reset). Use `y` for tokenizers that consume text strictly left-to-right; use `g` for finding matches anywhere ahead.

## Step 5: match results — CP3's `string[]` shape

One design decision governs everything: **match results are `string[]`, and "no match" is an empty array `[]`**, never JavaScript's `null`. (The current type system does not expose the matching `string[] | null` result here, so CP3 chose the shape that stays honest and simple: "some strings, possibly none".)

- **`exec(subject)`** (non-global): `[wholeMatch, group1, group2, ...]`; `[]` when nothing matches anywhere ahead. Stateful flags (`g`/`y`) continue from the cursor as in Step 4.
- **`match(subject)`** without `g`: one match in the same layout as `exec` — full match plus groups.
- **`match(subject)`** with `g`: *all* whole matches as a flat `string[]`, no groups included (the JavaScript global shape). This is the "give me every hit" tool:

```ts
const all = /\d+/g.match("a12b345c6"); // ["12", "345", "6"]
const one = /(\d+)-(\w+)/.match("42-cp3"); // ["42-cp3", "42", "cp3"]
```

Common pitfall: assuming a failed `exec` gives `null` and writing `if (result === null)`. The check is `result.length === 0`.

## Step 6: regexes inside strings — `split`

`string.split(separator)` accepts a string **or a RegExp**. With a regex, splitting is shape-based and *capture groups that participated join the result*:

```ts
const fields = "red,blue,green".split(/,/);   // ["red", "blue", "green"]
const words = "red   blue".split(/\s+/);      // ["red", "blue"] — one-or-more spaces, one cut
const withCaps = "a1b2c".split(/(\d)/);       // ["a", "1", "b", "2", "c"] — the captured digit stays!
```

Edge rules worth memorizing:

- No match anywhere → the result is the original subject as the single element.
- An empty match advances the scan by one byte (so splitting cannot loop forever on patterns that can match empty text).
- `split` does **not** read or modify the regex's `g`/`y` cursor. Splitting is cursor-neutral: safe to do with a regex you are also walking with `exec`. (The full string-method surface lives in [strings](../language/04-values-and-objects/05-strings/index.md).)

## Step 7: Unicode honesty — positions are bytes

CP3 strings are UTF-8 **byte** strings (see [text encoding](./20-text.md) and [strings](../language/04-values-and-objects/05-strings/index.md)). Regex offsets and the engine therefore work in **UTF-8 byte positions**, not JavaScript's UTF-16 code units. Plain consequence: for ASCII text everything feels familiar, but `.` matching and match offsets around non-ASCII characters can differ from JavaScript — and a match offset is a *byte* index, never directly a character index. Convert deliberately before using an offset to slice by characters. The `u`/`v` flags select UTF handling in the engine (`v` behaves as `u`); they do not make offsets UTF-16-based, and there is no grapheme segmentation anywhere in this surface. (In a `"native"` package, match indices are `isize` and match counts `usize`; typescript mode keeps `number`.)

## Step 8: one worked example, end to end

```ts
import console from "std/console";

const logLine = /^\[(\w+)\]\s+(\d+)-(\w+)$/;
const m = logLine.exec("[INFO] 42-cp3");

console.log(m.length === 0 ? "no match" : m[1] + " / " + m[2] + " / " + m[3]);
console.log(/cp3/i.test("Built with CP3"));
console.log("a12b345c6".split(/\d+/));

const allDigits = /\d+/g;
console.log(allDigits.match("a12b345c6"));
```

Expected output:

```text
INFO / 42 / cp3
true
["a", "b", "c"]
[12, 345, 6]-as-texts: ["12", "345", "6"]
```

(The last line prints `["12", "345", "6"]` in the runtime's array rendering.)

## How it works underneath

Patterns compile to the vendored PCRE2 engine. The lexer validates literal form and flags; the runtime compiles the pattern, and after roughly 32 match attempts on a pattern it may switch to JIT-compiled matching — same results, faster walking, no observable difference. Captures, flags, and the internal cursor obey the same CP3 rules on both paths. The cursor lives inside the regex object (hence sharing by reference), and CP3 deliberately exposes neither `lastIndex` nor match indices (`d` flag accepted, indices not surfaced). Pattern corner cases, error wording, and Unicode details are governed by the vendored engine — do not assume JavaScript RegExp parity, especially for patterns your security depends on.

## Performance and safety with hostile text

1. **Ambiguous patterns can burn CPU.** Nested quantifiers over ambiguous shapes (the classic "many ways to match the same text" trap) can make backtracking engines take exponential time on crafted input. Regex matching here is **synchronous** — it runs on your calling thread — so a pathological pattern on untrusted text stalls your whole program.
2. **Defenses:** cap input sizes before matching network/user data; prefer anchored, specific shapes over sprawling ones; test worst cases, not just happy ones. A benchmark on one easy string proves nothing about the adversarial string.
3. **Stateful regexes are shared mutable state.** A module-level `/.../g` literal reused across functions races its own cursor. Keep stateful regexes local to the walk that owns them, or create a fresh literal per walk.

## API summary

| Member | In one sentence |
| --- | --- |
| `/pattern/flags` | A regex literal; flags from `dgimsuvy`, validated at compile time; `/` in the pattern is escaped `\/` |
| `test(subject)` | `boolean` — does it match (from the cursor, if stateful)? |
| `exec(subject)` | `string[]` — `[whole, group1, …]` for the next match, `[]` for none |
| `match(subject)` | Non-global: like `exec`. Global (`g`): every whole match, no groups |
| `source` | The pattern text |
| `flags` | Canonical flag string |
| `string.split(regex)` | Shape-based splitting; participating captures join the result; cursor-neutral |

## Recap

1. A regex is a shape-description for text; literals need no import; flags are one-letter switches (`g` global, `i` insensitive, `m` multiline, `s` dotall, `u`/`v` UTF, `y` sticky, `d` accepted-no-op).
2. `test` asks yes/no; `exec` returns `[whole, groups...]`; no match is `[]`, never `null`; skipped groups are `""`.
3. `g`/`y` regexes carry a hidden cursor: calls walk forward, failure resets, copies share the walk, and `lastIndex` is not yours to touch.
4. `split(regex)` keeps participating captures and ignores the cursor.
5. Offsets are UTF-8 byte positions. Ambiguous patterns on hostile input are a performance and safety hazard — anchor, bound, and test the worst case.

Next chapter in course order: [Time and stopwatches](./21-time.md).
