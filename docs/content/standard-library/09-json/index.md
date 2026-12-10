---
title: "JSON"
---
`std/json` provides JSON parsing and serialization through its default namespace. Bind the import as `JSON` — the compiler recognizes the `JSON` namespace identifier:

```ts
import JSON from "std/json";
```

JSON is a data interchange format, not a general object snapshot. Values that are not part of the JSON data model require deliberate conversion before serialization.

## In this section

### Parsing

- [Parsing typed JSON](./01-parsing/01-parse-typed-json.md) - `JSON.parse<T>(text)` and runtime shape validation
- [Verifying and validating](./01-parsing/02-verify-and-validate.md) - `JSON.verify<T>(text)`, application constraints, and failure handling

### Stringifying

- [Stringifying a value](./02-stringifying/01-stringify-a-value.md)
- [Replacer and spacing options](./02-stringifying/02-replacer-and-space-options.md)

### Files

- [Parsing a file](./03-files/01-parse-a-file.md)
- [Stringifying to a file](./03-files/02-stringify-to-files.md)

### Streaming

- [Streaming parser](./04-streaming/01-streaming-parser.md) - incremental `JSON.parser<T>(...)` for chunked input

## Supported surface

The module exposes `parse<T>(text)`, the file-oriented `parseFileSync<T>` / `parseFile<T>` / `stringifyToFileSync` / `stringifyToFile` / `verify<T>` helpers, the streaming `parser<T>(onValue)` / `parser<T>(path, onValue)` factory (whose handle takes `write(chunk)` / `end()`), and `stringify(value, replacer?, space?)`. It is not a complete compatibility layer for every JavaScript `JSON` option; a reviver callback is not exposed.

## Signature reference

| Call | Result | Failure behavior |
| --- | --- | --- |
| `JSON.parse<T>(text)` | `T` | Type argument required (bare call is `CP3208`); malformed JSON or runtime shape mismatch throws a catchable error |
| `JSON.parseFileSync<T>(path)` | `T` | Type argument required (`CP3208`); throws a catchable error on read failure, malformed JSON, or a shape mismatch (including a missing required field) |
| `JSON.parseFile<T>(path)` | `Promise<T>` | Type argument required (`CP3208`); rejects with the same class of error on read/parse/shape failure |
| `JSON.stringify(value, replacer?, space?)` | JSON text as `string` | Unsupported values follow the serializer's runtime rules |
| `JSON.stringifyToFileSync(path, value)` | `void` | Overwrites the file; throws on a write error |
| `JSON.stringifyToFile(path, value)` | `Promise<void>` | Overwrites the file; rejects on a write error |
| `JSON.verify<T>(text)` | `boolean` | Type argument required (`CP3208`); never throws — `false` on malformed JSON, a duplicate key, or a shape mismatch (including a missing required field) |
| `JSON.parser<T>(onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers each top-level value (path `"$"`) to `onValue` — see the handle rows below |
| `JSON.parser<T>(path, onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers the values matching `path` (e.g. `"$.*"`, `"$.data.*"`) to `onValue` |
| `parser.write(chunk)` | `void` | `chunk` is `string \| Buffer`; throws synchronously (`ParseError`) when the chunk completes a malformed or mistyped value — that value never reaches the callback, and the parser is dead afterwards |
| `parser.end()` | `void` | Flushes a trailing scalar; throws synchronously if the input is truncated; returns nothing |

`replacer` is an ECMAScript replacer callback `(key, value) => replacement` (returning `undefined` omits a property) or a `string[]` allowlist of property names; `space` (number or string) controls pretty-print indentation. For back-compat, `stringify(value, indentNumber)` is still accepted as the second argument. A reviver callback is not exposed.

## Related pages

- [File system](../04-fs.md) — `JSON.parseFile` / `stringifyToFile` ride the file API; `fs.readFileSync` is the raw text path
- [Cryptography](../10-crypto.md) — hashing and authenticating payloads before storage
