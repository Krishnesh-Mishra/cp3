---
title: JSON
---
JSON is a text format for structured data: objects, arrays, numbers, strings, booleans and null. `std/json` converts between JSON text and CP3 values. Parsing is typed: the expected shape is named explicitly (`JSON.parse<Person>(text)`) and the decoded value is validated against that shape at run time.

Bind the import as `JSON`; the compiler recognizes that namespace identifier:

```ts
import JSON from "std/json";
```

The full treatment is in the [json guide](/standard-library/09-json/); this page is a lookup table.

## Members

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `JSON.parse` | `parse<T>(text: string): T` | JSON text, and the expected shape in `<>` (required) | `T` | Parses the text and checks it against shape `T`. Writing `JSON.parse(text)` without `<T>` is a compile error (`CP3208`). Malformed JSON or a shape mismatch throws a catchable error. |
| `JSON.parseFileSync` | `parseFileSync<T>(path: string): T` | A file path, and the expected shape in `<>` (required, `CP3208` without it) | `T` | Reads a file and parses it like `parse`, doing everything right away. Throws on read/parse/shape failure. |
| `JSON.parseFile` | `parseFile<T>(path: string): Promise<T>` | A file path, and the expected shape in `<>` (required, `CP3208` without it) | `Promise<T>` | The waiting version of `parseFileSync`: rejects with the same errors instead of throwing on the spot. |
| `JSON.stringify` | `stringify(value: unknown, replacer?: ((key: string, value: unknown) => unknown) \| string[] \| number, space?: number \| string): string` | A value; optionally a `replacer` (see below) and `space` for indentation | `string` | Turns a value into JSON text. No type argument is taken — the value carries its own type. `replacer` may be a `(key, value) => replacement` function, a list of allowed key names, **or** — the older CP3 habit — just a number saying how much to indent. `space` (number or text) sets the pretty-print indentation. |
| `JSON.stringifyToFileSync` | `stringifyToFileSync(path: string, value: unknown): void` | A file path and a value | `void` | Serializes the value like `stringify`, then **overwrites** the file with it. Throws on a write error. |
| `JSON.stringifyToFile` | `stringifyToFile(path: string, value: unknown): Promise<void>` | A file path and a value | `Promise<void>` | The waiting version of the above: overwrites, rejects on a write error. |
| `JSON.verify` | `verify<T>(text: string): boolean` | JSON text, and the expected shape in `<>` (required, `CP3208` without it) | `boolean` | Applies the rules of `parse` without throwing: answers yes only if the text parses *and* fits shape `T`. Never throws — malformed JSON, a duplicated key, or a wrong shape all simply answer `false`. |
| `JSON.parser` | `parser<T>(onValue: (value: T) => undefined): StreamParser` · `parser<T>(path: string, onValue: (value: T) => undefined): StreamParser` | A callback for each finished value; optionally a path picking *which* values to deliver (default `"$"`, the top level). The type argument is required (`CP3208` without it) | `StreamParser` | A streaming reader for JSON arriving in pieces: feed it text with the handle's `write(chunk)` and finish with `end()`; each completed value matching the path is handed to your callback, already checked against `T` (same rules as `parse`). The path understands `"$"`, `"$.*"`, `"$.data.*"` and similar wildcards. |

## The rules that matter

- **Duplicate keys are an error.** A JSON object repeating a key throws in `parse` (and makes `verify` answer `false`).
- Escapes inside text are the standard `\" \\ \/ \b \f \n \r \t \uXXXX`; anything else is an "unknown escape" error.
- Supported shapes: plain objects written inline, interfaces, primitives and lists of primitives. Required vs optional keys and extra keys are checked, and key names match case-sensitively.
- In a `"native"` project, integer-typed fields of `T` are converted exactly: a fractional JSON number for an integer field is a `SyntaxError`, and an out-of-range integer is a `RangeError` — the same checked-conversion rules as the global `parseTo<T>(value)` conversion (which is not a `JSON` member; a global `parseTo` call with a non-literal string outside a `try` block draws warning `CP3521`). Native integers are likewise serialized by `stringify` as their exact decimal text, with no floating-point detour; `NaN` and infinities serialize as `null`.
- There is **no reviver** callback (the second-argument hook that transforms values while parsing). `stringify`'s `replacer` exists; parsing has no twin. This module is deliberately not a complete JavaScript-JSON clone.
- `stringify` on functions, class instances, maps, sets and buffers follows the serializer's own rules — do not expect useful output from those.
- `parseFile`/`stringifyToFile` ride on the [file system](./fs.md) API, and the `stringifyToFile*` pair overwrites — it never appends.
- Streaming details: `write(chunk)` is synchronous and delivers every value it completes before returning. It accepts text or `Buffer` chunks (for example forwarded file-stream data). `end()` flushes a trailing plain value, throws on cut-off input, and returns nothing. Errors throw synchronously from the very `write`/`end` that completed the bad value; that value never reaches your callback, earlier deliveries stay delivered, and the parser is finished after any throw.

Behavior details: [json guide](/standard-library/09-json/)
