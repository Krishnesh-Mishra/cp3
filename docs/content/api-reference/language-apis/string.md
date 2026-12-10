---
title: String
---
A `string` value is a sequence of characters stored as UTF-8 bytes. Methods operate on string values and return new strings; the receiver is not modified. A *method* is invoked with dot syntax, as in `name.toUpperCase()`. Positions are counted in two units in CP3 — bytes and whole characters — as noted per method below.

Storage as UTF-8 bytes affects `length` and `charCodeAt`, which count bytes rather than characters. No import is required. The step-by-step treatment is in the [strings guide](/language/04-values-and-objects/05-strings/); this page is a lookup table.

## Looking at one character

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `length` | `length` | — | `number` | How many bytes the text takes up. Plain ASCII characters are 1 byte each; some others (like `é`) take 2, so this can be more than the character count. |
| `text[index]` | `text[index]` | `index`: byte position | `number` | The raw byte value at that byte position — the same number `charCodeAt` gives. |
| `charAt` | `charAt(index: number): string` | `index`: character position, counting whole characters from 0 | `string` | The whole character at that spot. If there is no character there, you get `""` (empty text). |
| `at` | `at(index: number): string` | `index`: character position | `string` | Same as `charAt` in CP3. Unlike JavaScript, a negative position does **not** count from the end — it just finds nothing. |
| `charCodeAt` | `charCodeAt(index: usize): number` | `index`: byte position | `number` | The byte value at that byte position. If there is no byte there, the result is `NaN` (the "not a number" value). |
| `codePointAt` | `codePointAt(index: usize): number` | `index`: character position, counting whole characters | `number` | The character's Unicode number (its entry number in the worldwide character table). `NaN` when there is no character there. |

Looping over text with `for...of` visits whole characters, one by one. CP3 never merges characters into "graphemes" and never normalises accents — a letter plus its combining accent counts as two characters.

## Making text from numbers

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `String.fromCharCode` | `String.fromCharCode(...codes: number[]): string` | Any number of byte values | `string` | Makes text out of byte values, one byte each (values wrap around every 256). The reverse of `charCodeAt`. No values → `""`. |
| `String.fromCodePoint` | `String.fromCodePoint(...codes: number[]): string` | Any number of Unicode character numbers | `string` | Makes the real printed characters from their Unicode numbers. A number that is not a valid character stops the program with a `RangeError`. No values → `""`. |
| `String.raw` | `String.raw(chunk: string): string` / `String.raw(parts: string[], ...subs: string[]): string` | A piece of text, or pieces plus inserted values | `string` | Hands back your text exactly as written, with nothing escaped or interpreted. CP3 has no tagged templates, so this is the plain function form. |
| `String()` | `String(value): string` | Anything | `string` | Turns any value into its text form. |

## Finding things in text

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `includes` | `includes(search: string): boolean` | The text to look for | `boolean` | Answers yes or no: is the searched text in there somewhere? |
| `startsWith` | `startsWith(search: string): boolean` | The text to look for | `boolean` | Yes if the text begins with the searched text. |
| `endsWith` | `endsWith(search: string): boolean` | The text to look for | `boolean` | Yes if the text ends with the searched text. |
| `indexOf` | `indexOf(search: string, fromIndex?: number): number` | Text to find, and optionally where to start looking | `number` | Byte position of the first match, or `-1` when it is not there. |
| `lastIndexOf` | `lastIndexOf(search: string, fromIndex?: number): number` | Text to find, and optionally where to start looking backwards from | `number` | Byte position of the last match, or `-1`. |
| `matchAll` | `matchAll(regexp: RegExp): string[][]` | A pattern (regular expression) with the `g` flag | `string[][]` | Every match of the pattern as a list of lists: each inner list is one match followed by its captured groups. See [regular expressions](/standard-library/17-regular-expressions). |

Searching above looks for exact text, letter for letter — it does not treat `search` as a pattern, and byte positions are reported, not character positions.

## Cutting out a piece

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `slice` | `slice(start?: number, end?: number): string` | Start and end byte positions (end not included) | `string` | A copy of the piece between the two positions. Negative positions count back from the end. |
| `substring` | `substring(start: number, end?: number): string` | Start byte position, and optionally an end position (not included) | `string` | A copy of a piece, like `slice`, except negative positions are treated as 0 and the ends swap if they are backwards. |

Both work in bytes, so cutting in the middle of a multi-byte character can produce broken text. When in doubt, take characters one at a time with `charAt` instead.

## Swapping and splitting

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `replace` | `replace(search: string \| RegExp, replacement: string): string` | What to find, and what to put in its place | `string` | A copy with the first match swapped out. With a global (`g`) pattern, every match is swapped. The replacement text is used exactly as typed — `$` starts nothing special. |
| `replaceAll` | `replaceAll(search: string \| RegExp, replacement: string): string` | What to find, and what to put in its place | `string` | A copy with every match swapped out. A pattern without the `g` flag is an error at run time. |
| `split` | `split(separator: string \| RegExp): string[]` | The dividing text or pattern | `string[]` | Cuts the text at every separator and returns the pieces as a list. Plain text separators match letter for letter. |

The original text is never changed; these methods always return a new string.

## Tidying, case, padding and repeating

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `trim` | `trim(): string` | — | `string` | Removes blank-ish characters (spaces, tabs, line breaks) from both ends. |
| `trimStart` | `trimStart(): string` | — | `string` | Removes those characters from the start only. |
| `trimEnd` | `trimEnd(): string` | — | `string` | Removes those characters from the end only. |
| `toUpperCase` | `toUpperCase(): string` | — | `string` | Turns `a`–`z` into `A`–`Z`. Accented and non-English letters are left alone. |
| `toLowerCase` | `toLowerCase(): string` | — | `string` | Turns `A`–`Z` into `a`–`z`. Other letters are left alone. |
| `repeat` | `repeat(count: number): string` | How many copies to make | `string` | The text repeated that many times in a row. A negative count behaves like 0. |
| `padStart` | `padStart(length: number, pad?: string): string` | Target length, and optional filler text (default one space) | `string` | Pads the front with filler until the text reaches the target length. Already-longer text is unchanged. |
| `padEnd` | `padEnd(length: number, pad?: string): string` | Target length, and optional filler text (default one space) | `string` | Pads the back instead: `"7".padEnd(3, "0")` gives `"700"`. |

## Joining text with `+`

| Form | Behaviour |
| --- | --- |
| `text + text` | The two pieces stick together into one longer string. |
| `text + anything else` | A compile error (`CP3411`) — CP3 will not guess how to print the other value inside the text. |

To include a number or another value in text, use a template literal (`` `total: ${n}` ``) or convert first with `String(n)`. See [concatenation and conversion](/language/04-values-and-objects/05-strings/06-concatenation-and-conversion).

## Related pages

- [Global functions](./global-functions.md) — `String`, `atob`, `btoa`, `structuredClone`
- [Arrays](./array.md) — the list type that `split` hands back
- [Regular expressions](/standard-library/17-regular-expressions) — pattern searching in depth
