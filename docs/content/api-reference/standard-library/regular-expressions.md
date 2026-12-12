---
title: Regular expressions
---
A *regular expression* is a pattern describing a set of strings, used to search text for substrings matching the pattern. A literal `/pattern/flags` creates a `RegExp` value compiled by a vendored PCRE2 engine. CP3 strings are UTF-8 byte strings; match positions are byte positions, not JavaScript UTF-16 code units.

There is no `std/regex` module: patterns are written directly in source code between slashes, optionally followed by flag letters, as in `/[0-9]{3}/g`. The full treatment is in the [regular expressions guide](/standard-library/17-regular-expressions); this page is a lookup table.

## Flags (the letters after the closing slash)

| Flag | What it changes |
| --- | --- |
| `g` | Global: `test`/`exec` remember where they stopped, so repeated calls walk through the text match by match. |
| `i` | Ignore case: `abc` also matches `ABC`. |
| `m` | Multiline: `^` and `$` match at line starts/ends, not only at the whole text's edges. |
| `s` | Dot-all: `.` also matches line breaks. |
| `u` | UTF mode (PCRE2's UTF support). |
| `v` | Accepted as UTF mode too (treated like `u`). |
| `y` | Sticky: matches only exactly at the current position. |
| `d` | Accepted, but match indices are not exposed — harmless to write. |

Unknown or repeated flags are compile-time errors, and a literal `/` inside the pattern must be escaped as `\/`. The `flags` property (below) reports flags back in canonical order.

## `RegExp` members (a closed surface — anything else is a member error)

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `test` | `test(subject: string): boolean` | The text to check | `boolean` | Yes if the pattern matches anywhere in the text (with `g`/`y`, "anywhere" means from the remembered position). |
| `match` | `match(subject: string): string[]` | The text to search | `string[]` | Every match of the pattern in the text: with `g`, the whole matches only; without `g`, the first match plus its captured groups. No match gives an empty list — never `null`. |
| `exec` | `exec(subject: string): string[]` | The text to search | `string[]` | One match plus its captured groups: `[fullMatch, group1, …]`. With `g`/`y` the search resumes where the last call stopped, and a failed match resets that cursor. A group that did not take part comes back as `""`, not `undefined`. |
| `source` | `source: string` | — | `string` | The pattern text itself, exactly as written in the literal. |
| `flags` | `flags: string` | — | `string` | The flags, in canonical order. |

Two quirks worth remembering: the remembered `g`/`y` position is shared by copies of the same pattern (passing the literal to two variables still shares one cursor), and that position (`lastIndex` in JavaScript) is **not** readable or writable here. Named groups are not part of this surface.

## String methods that accept a pattern

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `split` | `split(separator: string \| RegExp): string[]` | The divider (text or pattern) | `string[]` | Cuts the text at every separator. Pattern splitting keeps participating capture groups in the pieces; no match returns the whole text; an empty match steps forward one byte. It does not touch any `g`/`y` cursor. |
| `replace` | `replace(search: string \| RegExp, replacement: string): string` | What to find and what to put instead | `string` | A copy with the first match swapped out — or every match, when the pattern is global. Plain text searches match letter for letter. |
| `replaceAll` | `replaceAll(search: string \| RegExp, replacement: string): string` | What to find and what to put instead | `string` | A copy with every match swapped out. A pattern without the `g` flag is a run-time `TypeError`. |
| `matchAll` | `matchAll(regexp: RegExp): string[][]` | A pattern **with** the `g` flag | `string[][]` | Every match as a list of lists (`[full, group1, …]` per match, the `exec` shape). The scan stops after the first empty match. (Also on the [String page](../language-apis/string.md).) |
| `match` | `match(regexp: RegExp): string[] \| null` | A pattern | `string[] \| null` | The string-side spelling: every whole match for a global pattern, or a one-element array with the whole match for a non-global one (capture groups are **not** included — use `exec` for those); `null` when there is no match. Note this differs from the `RegExp` object's own `match` above, which returns `[]` for no match and includes groups. |
| `search` | `search(regexp: RegExp): number` | A pattern | `number` | The byte index of the first match, or `-1` when there is none. |

Regex behaviour comes from the vendored PCRE2 engine, not from your host machine; after about 32 match attempts on one pattern the runtime may switch to a JIT-compiled matcher with identical results. Avoid convoluted nested quantifiers on untrusted input (such patterns can be forced to run in excessive time — matching is synchronous) and measure adversarial cases.

Behavior details: [regular expressions guide](/standard-library/17-regular-expressions)
