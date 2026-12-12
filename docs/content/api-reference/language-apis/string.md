---
title: String
---
A `string` value is a sequence of characters stored as UTF-8 bytes. Methods operate on string values and return new strings; the receiver is not modified. A *method* is invoked with dot syntax, as in `name.toUpperCase()`. Positions are counted in two units in CP3 — bytes and whole characters — as noted per method below.

Storage as UTF-8 bytes affects `length` and `charCodeAt`, which count bytes rather than characters. No import is required. The step-by-step treatment is in the [strings guide](/language/04-values-and-objects/05-strings/); this page is a lookup table.

## Looking at one character

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `length` | `length` | — | `number` | How many bytes the text takes up. Plain ASCII characters are 1 byte each; some others (like `é`) take 2, so this can be more than the character count. |
| `text[index]` | `text[index]` | `index`: byte position; a negative position counts back from the last byte (D99) | `number` | The raw byte value at that byte position — the same number `charCodeAt` gives. A position still out of range after that adjustment, or a fractional/non-integer position, is a hard `RangeError` that exits the program (not catchable). |
| `charAt` | `charAt(index: number): string` | `index`: character position, counting whole characters from 0 | `string` | The whole character at that spot. If there is no character there — including for a negative position, which does **not** wrap here — you get `""` (empty text). |
| `at` | `at(index: number): string` | `index`: character position; a negative position counts back from the last character (D99) | `string` | The whole character at that spot, like `charAt` for non-negative positions. A position still out of range after the D99 adjustment gives `""`. |
| `charCodeAt` | `charCodeAt(index: usize): number` | `index`: byte position | `number` | The byte value at that byte position. If there is no byte there — past the end, negative, fractional, or non-finite — the result is `NaN` (the "not a number" value). Negative positions do not wrap here. |
| `codePointAt` | `codePointAt(index: usize): number` | `index`: character position, counting whole characters | `number` | The character's Unicode number (its entry number in the worldwide character table). `NaN` when there is no character there, including for negative or fractional positions. |
| `isWellFormed` | `isWellFormed(): boolean` | — | `boolean` | Yes if the byte string is strictly well-formed UTF-8. Ill-formed bytes can enter a string via `String.fromCharCode` or `Buffer` decoding. |
| `toWellFormed` | `toWellFormed(): string` | — | `string` | The string with each ill-formed UTF-8 byte sequence replaced by one U+FFFD replacement character. Well-formed input is returned unchanged. |

Looping over text with `for...of` visits whole characters, one by one. CP3 never merges characters into "graphemes" and never normalises accents — a letter plus its combining accent counts as two characters.

## Making text from numbers

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `String.fromCharCode` | `String.fromCharCode(...codes: number[]): string` | Any number of byte values | `string` | Makes text out of byte values, one byte each (values wrap around every 256). The reverse of `charCodeAt`. No values → `""`. |
| `String.fromCodePoint` | `String.fromCodePoint(...codes: number[]): string` | Any number of Unicode character numbers (fractional values are truncated) | `string` | Makes the real printed characters from their Unicode numbers. A number outside `0..0x10FFFF`, or a surrogate value, stops the program with a hard `RangeError`. No values → `""`. |
| `String.raw` | `String.raw(chunk: string): string` / `String.raw(parts: string[], ...subs: string[]): string` | A piece of text, or pieces plus inserted values (converted to text) | `string` | Hands back your text exactly as written, with nothing escaped or interpreted. CP3 has no tagged templates, so this is the plain function form. |
| `String()` | `String(value): string` | Anything | `string` | Turns any value into its text form. |

## Finding things in text

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `includes` | `includes(search: string): boolean` | The text to look for | `boolean` | Answers yes or no: is the searched text in there somewhere? |
| `startsWith` | `startsWith(search: string): boolean` | The text to look for | `boolean` | Yes if the text begins with the searched text. |
| `endsWith` | `endsWith(search: string): boolean` | The text to look for | `boolean` | Yes if the text ends with the searched text. |
| `indexOf` | `indexOf(search: string, fromIndex?: number): number` | Text to find, and optionally a starting **character** position (counting whole characters; negative values clamp to the start) | `number` | Character position of the first match at or after `fromIndex`, or `-1` when it is not there. |
| `lastIndexOf` | `lastIndexOf(search: string, fromIndex?: number): number` | Text to find, and optionally a starting **character** position to search backwards from (a match may start at that position and extend past it) | `number` | Character position of the last match, or `-1`. |
| `search` | `search(regexp: RegExp): number` | A pattern (regular expression) | `number` | Character position of the first pattern match, or `-1` when there is none. |
| `match` | `match(regexp: RegExp): string[] \| null` | A pattern (regular expression) | `string[] \| null` | The matches of the pattern: with a global (`g`) pattern, every whole match; without `g`, a one-element list holding the whole (first) match — capture groups are not included, use `matchAll`/`exec` for those. `null` when there is no match. |
| `matchAll` | `matchAll(regexp: RegExp): string[][]` | A pattern (regular expression) with the `g` flag | `string[][]` | Every match of the pattern as a list of lists: each inner list is one match followed by its captured groups. A pattern without `g` is a hard `TypeError` that exits the program, and the scan stops after the first empty match. See [regular expressions](/standard-library/17-regular-expressions). |

Searching above looks for exact text, letter for letter — it does not treat `search` as a pattern. `indexOf`/`lastIndexOf`/`search` report **character (code-point) positions**, not byte positions, and their optional starting position counts characters too, so a result lines up with `charAt`/`codePointAt` rather than with the byte APIs (`text[i]`, `slice`) on multibyte text.

## Cutting out a piece

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `slice` | `slice(start?: number, end?: number): string` | Start and end byte positions (end not included) | `string` | A copy of the piece between the two positions. Negative positions count back from the end. |
| `substring` | `substring(start: number, end?: number): string` | Start byte position (required), and optionally an end position (not included) | `string` | A copy of a piece, like `slice`, except negative positions are treated as 0 and the ends swap if they are backwards. |
| `substr` | `substr(start: number, length?: number): string` | Start byte position, and optionally how many bytes to take | `string` | The legacy JavaScript form (deprecated upstream in favour of `slice`/`substring`): a piece starting at `start`, up to `length` bytes long. A negative start counts back from the byte length (clamped at 0); an omitted length runs to the end; a negative length gives `""`. |

All of these work in bytes, so cutting in the middle of a multi-byte character can produce broken text. When in doubt, take characters one at a time with `charAt` instead.

## Swapping and splitting

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `replace` | `replace(search: string \| RegExp, replacement: string): string` | What to find, and what to put in its place | `string` | A copy with the first match swapped out. With a global (`g`) pattern, every match is swapped. The replacement text is used exactly as typed — `$` starts nothing special. An empty search string changes nothing. |
| `replaceAll` | `replaceAll(search: string \| RegExp, replacement: string): string` | What to find, and what to put in its place | `string` | A copy with every match swapped out. A pattern without the `g` flag is an error at run time. |
| `split` | `split(separator: string \| RegExp): string[]` | The dividing text or pattern | `string[]` | Cuts the text at every separator and returns the pieces as a list. Plain text separators match letter for letter. |

The original text is never changed; these methods always return a new string.

## Tidying, case, padding and repeating

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `trim` | `trim(): string` | — | `string` | Removes blank-ish characters from both ends. The recognised set is exactly six ASCII characters (space, tab, line feed, vertical tab, form feed, carriage return); Unicode spaces such as a non-breaking space are kept. |
| `trimStart` | `trimStart(): string` | — | `string` | Removes those characters from the start only. |
| `trimEnd` | `trimEnd(): string` | — | `string` | Removes those characters from the end only. |
| `toUpperCase` | `toUpperCase(): string` | — | `string` | Turns ASCII `a`–`z` into `A`–`Z`. Accented and non-English letters are left alone (no Unicode case folding). |
| `toLowerCase` | `toLowerCase(): string` | — | `string` | Turns ASCII `A`–`Z` into `a`–`z`. Other letters are left alone. |
| `toLocaleUpperCase` | `toLocaleUpperCase(locale?: string): string` | Optionally one locale name (a single `string`, not a list) | `string` | Same ASCII-only mapping as `toUpperCase`: CP3 carries no locale data, so the locale argument is accepted and ignored. |
| `toLocaleLowerCase` | `toLocaleLowerCase(locale?: string): string` | Optionally one locale name (a single `string`, not a list) | `string` | Same ASCII-only mapping as `toLowerCase`; the locale argument is accepted and ignored. |
| `repeat` | `repeat(count: number): string` | How many copies to make (truncated to a whole number) | `string` | The text repeated that many times in a row. A count of 0, negative, or `NaN` gives `""` — unlike JavaScript, it does not throw. |
| `padStart` | `padStart(length: number, pad?: string): string` | Target **byte** length, and optional filler text (default one space) | `string` | Pads the front with filler until the text reaches the target byte length. Already-longer text (or an empty filler) is unchanged. |
| `padEnd` | `padEnd(length: number, pad?: string): string` | Target **byte** length, and optional filler text (default one space) | `string` | Pads the back instead: `"7".padEnd(3, "0")` gives `"700"`. |

## Joining text with `+` and `concat`

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `concat` | `concat(...values: string[]): string` | Any number of strings (zero allowed) | `string` | The receiver with each value appended, in order. CP3 restricts the arguments to `string`; it does not stringify other kinds the way JavaScript would. |

| Form | Behaviour |
| --- | --- |
| `text + text` | The two pieces stick together into one longer string. |
| `text + anything else` | A compile error (`CP3411`) — CP3 will not guess how to print the other value inside the text. |

To include a number or another value in text, use a template literal (`` `total: ${n}` ``) or convert first with `String(n)`. See [concatenation and conversion](/language/04-values-and-objects/05-strings/06-concatenation-and-conversion).

## Related pages

- [Global functions](./global-functions.md) — `String`, `atob`, `btoa`, `structuredClone`
- [Arrays](./array.md) — the list type that `split` hands back
- [Regular expressions](/standard-library/17-regular-expressions) — pattern searching in depth
