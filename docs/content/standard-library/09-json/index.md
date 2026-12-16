---
title: "JSON"
---
## Definition

Programs speak different internal languages. A web service written in one language must hand data to a program written in another; that data must survive being stored in a file and read back by a third program next year. **JSON** (JavaScript Object Notation) is the agreed neutral envelope for that exchange: a text format built from exactly six kinds of value — objects with string keys, arrays, strings, numbers, booleans, and null. Nothing else exists in JSON. No functions, no class instances, no dates-as-dates (dates travel as strings), no maps-as-maps.

`std/json` is the customs office for that envelope, in both directions:

- **`stringify`** — your CP3 value → JSON text (for sending, storing, logging).
- **`parse<T>`** — JSON text → a CP3 value, *checked against the shape `T` you demand*. This checking is the heart of the module: CP3 does not trust the text; it validates the decoded shape at runtime and refuses mismatches.
- **`verify<T>`** — the same checking, answering only yes/no, never throwing.
- **File twins** (`parseFile`, `stringifyToFile`, sync and promise forms) — the same customs office with a file door.
- **Streaming parser** (`parser<T>(...)`) — for input that arrives in chunks too large or too incremental to hold as one string: each completed value is checked and delivered the moment it finishes.

Step 0, the import — note the binding name, it is load-bearing:

```ts
import JSON from "std/json";
```

Bind the import as `JSON`. The compiler recognizes the `JSON` namespace identifier; other spellings are not the module. Values that are not part of the JSON data model (functions, class instances with behavior, maps, buffers, closures) require deliberate conversion **before** serialization — JSON is a data interchange format, not an object snapshot. Chapter 02 explains exactly what happens to non-JSON values.

## The four chapters

1. [Reading JSON text into values](./01-parsing/index.md) — [Parsing typed JSON](./01-parsing/01-parse-typed-json.md) (`JSON.parse<T>`, the mandatory type argument, runtime shape validation) and [Verifying and validating](./01-parsing/02-verify-and-validate.md) (`JSON.verify<T>` plus application-level rules).
2. [Turning values into JSON text](./02-stringifying/index.md) — [Stringifying a value](./02-stringifying/01-stringify-a-value.md) and [Replacer and spacing options](./02-stringifying/02-replacer-and-space-options.md) (callback replacer, allowlist, `space` indentation, the legacy number form).
3. [JSON in files](./03-files/index.md) — [Parsing a file](./03-files/01-parse-a-file.md) and [Stringifying to a file](./03-files/02-stringify-to-files.md).
4. [Streaming large JSON](./04-streaming/index.md) — [Streaming parser](./04-streaming/01-streaming-parser.md) (incremental `JSON.parser<T>(...)` with path selection).

## Signature reference

| Call | Result | Failure behavior |
| --- | --- | --- |
| `JSON.parse<T>(text)` | `T` | Type argument required (bare call is `CP3208`); malformed JSON or runtime shape mismatch throws a catchable error |
| `JSON.parseFileSync<T>(path)` | `T` | Type argument required (`CP3208`); throws on read failure, malformed JSON, or shape mismatch (including a missing required field) |
| `JSON.parseFile<T>(path)` | `Promise<T>` | Type argument required (`CP3208`); rejects with the same class of error on read/parse/shape failure |
| `JSON.stringify(value, replacer?, space?)` | JSON text as `string` | Unsupported values follow the serializer's runtime rules (chapter 02) |
| `JSON.stringifyToFileSync(path, value)` | `void` | Overwrites the file; throws on write error |
| `JSON.stringifyToFile(path, value)` | `Promise<void>` | Overwrites the file; rejects on write error |
| `JSON.verify<T>(text)` | `bool` | Type argument required (`CP3208`); never throws — `false` on malformed JSON, a duplicate key, or a shape mismatch |
| `JSON.parser<T>(onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers each top-level value (path `"$"`) to `onValue` |
| `JSON.parser<T>(path, onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers values matching `path` (e.g. `"$.*"`, `"$.data.*"`) |
| `parser.write(chunk)` | `void` | `chunk` is `string \| Buffer`; throws synchronously (`ParseError`) when the chunk completes a malformed or mistyped value — that value never reaches the callback, and the parser is dead afterwards |
| `parser.end()` | `void` | Flushes a trailing scalar; throws synchronously if input is truncated |

`replacer` is an ECMAScript replacer callback `(key, value) => replacement` (returning `undefined` omits a property) or a `string[]` allowlist of property names; `space` (number or string) controls pretty-print indentation. For back-compat, `stringify(value, indentNumber)` is still accepted as the second argument. A reviver callback is not exposed.

## Combined example

```ts
import console from "std/console";
import JSON from "std/json";

interface Settings {
  retries: f64;
  endpoint: string;
}

const settings = JSON.parse<Settings>('{"retries":3,"endpoint":"https://api.example.com"}');
console.log(settings.endpoint, settings.retries * 2);
console.log(JSON.stringify(settings));
console.log(JSON.verify<Settings>('{"retries":"three"}')); // false — shape mismatch, no throw
```

Expected output:

```text
https://api.example.com 6
{"retries":3,"endpoint":"https://api.example.com"}
false
```

## Recap and next step

1. JSON is a six-value neutral envelope; the module converts both ways, and `parse<T>` *validates* — it does not merely cast.
2. The type argument is mandatory on every typed entry point (`CP3208` without it).
3. Files and streaming reuse the exact same validation engine; only the door changes.

Next: [Parsing typed JSON](./01-parsing/01-parse-typed-json.md).
Related: [File system](../04-fs/) for the raw text path, [cryptography](../10-crypto/) for hashing payloads before storage.
