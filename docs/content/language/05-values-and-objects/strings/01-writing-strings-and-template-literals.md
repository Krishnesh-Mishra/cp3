---
title: Writing Strings and Template Literals
---
## What this lesson covers

`string` is CP3's text kind. This short lesson teaches text *as a type*: how string values are written, what a **template literal** is, and the single encoding fact that differs from JavaScript behaviour. All operations on text — searching, splitting, padding, case-folding — are taught in the lessons that follow in this chapter; this opening lesson covers the kind itself.

## The words in plain language

- A **`string`** is a sequence of text characters: `"Hello"`, `"Ada Lovelace"`, `""` (empty text).
- A **string literal** is text written directly in quotes in the source.
- A **template literal** is text in backticks with `${...}` holes: `` `Hello, ${name}!` ``. At run time each hole is filled with the current value of the expression inside it, converted to text. In other words: a template literal is a sentence with blanks the program fills in.
- **UTF-8** is the encoding CP3 uses to store text: each character becomes one or more bytes. It matters on exactly one page of this course — the meaning of `.length` — because it differs from JavaScript.

## Writing text, two ways

```ts
import console from "std/console";

const label: string = "report";
const count = 3;
const message = `generated: ${label}, ${count} items`;

console.log(message);
console.log("plain " + "concatenation");
```

Expected output:

```text
generated: report, 3 items
plain concatenation
```

1. `"..."` makes ordinary text. Joining two pieces with `+` is concatenation; the result is still a `string`.
2. `` `...` `` makes a template literal. `${label}` and `${count}` are filled with the *current values* when the line runs, and numbers are converted to text by the runtime formatter: whole numbers print without a trailing `.0` (`3`, and `24.25` stays `24.25`).
3. There are no tagged templates and no template-literal *types* in CP3: an interpolation is a run-time value, never something that can be written as an annotation. Where a kind made of specific texts is needed, write the literal union (`"a" | "b"`) — see [Literal Types](/language/09-advanced-types/05-literal-types).

## The encoding fact (read this before trusting `.length`)

CP3 stores strings as UTF-8. JavaScript stores them as UTF-16 code units. Consequences:

- `text.length` in CP3 counts **bytes**, not JavaScript-style code units. For plain ASCII they agree; for accented letters, emoji, and most non-English text they do not.
- Character-oriented methods (indexing by character, `charAt`, code points) follow their own specified rules — do not port JavaScript code that assumes `length` counts UTF-16 units without checking the [Strings page](/language/05-values-and-objects/strings) and the [Text chapter](/standard-library/20-text).

## String operations

"String operations" (search, slice, split, trim, padding, casing, encoding conversions, and the `String(...)` conversion global) are taught in the lessons that follow in this chapter:

- [Strings](/language/05-values-and-objects/strings) — every string operation, from length and indexing to splitting.
- [Text](/standard-library/20-text) — the standard text/encoding surface.
- [Parsing and Formatting Numbers](/language/04-numbers/06-parsing-and-formatting-numbers) — `String(value)`, `atob`/`btoa`, and the parse family.

This page's one job was the kind itself: assignment to a `string` binding must be text (or a union member that is text), interpolation produces text, and text is stored as UTF-8 bytes.

## Common pitfalls

- **Porting JS `.length` assumptions.** Byte length ≠ character count outside ASCII.
- **Trying to annotate with a template.** `` let x: `a-${string}` `` is not a CP3 form; use a literal union or plain `string`.
- **Expecting `${}` holes to stay live.** The fill-in happens when the line runs, once. Later changes to the variables do not rewrite the finished string.

## Recap

- `string` is text; write it with `"..."`, build it with `+` or a template literal `` `...${value}...` ``.
- Template holes are filled at run time with current values.
- Storage is UTF-8, so `.length` counts bytes — check the operations pages before porting JavaScript text code.

Next lesson: [Booleans](/language/03-data-types/01-booleans).
