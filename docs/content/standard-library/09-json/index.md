---
title: "JSON"
---
JSON represents data with objects, arrays, strings, numbers, booleans and `null`. Use `std/json` to decode these values into a declared CP3 type or to encode a CP3 value as text.

```ts
import JSON from "std/json";

interface Station {
  id: string;
  active: bool;
}

const station = JSON.parse<Station>('{"id":"A","active":true}');
const text = JSON.stringify({ id: station.id, active: station.active });
```

The type argument tells the decoder which properties to require and how to interpret their values. A syntactically valid document with `"active": "yes"` fails this check because `active` must be a boolean. Use `JSON.verify<Station>` when only the validation result matters.

For input that arrives in chunks, `JSON.parser<T>` delivers values as they become complete. The file functions combine reading or writing a path with the same conversions.

## Reading and writing JSON

1. [Reading JSON text into values](./01-parsing/index.md) — [Parsing typed JSON](./01-parsing/01-parse-typed-json.md) (`JSON.parse<T>`, the mandatory type argument, runtime shape validation) and [Verifying and validating](./01-parsing/02-verify-and-validate.md) (`JSON.verify<T>` plus application-level rules).
2. [Turning values into JSON text](./02-stringifying/index.md) — [Stringifying a value](./02-stringifying/01-stringify-a-value.md) and [Replacer and spacing options](./02-stringifying/02-replacer-and-space-options.md) (callback replacer, allowlist, `space` indentation).
3. [JSON in files](./03-files/index.md) — [Parsing a file](./03-files/01-parse-a-file.md) and [Stringifying to a file](./03-files/02-stringify-to-files.md).
4. [Streaming large JSON](./04-streaming/index.md) — [Streaming parser](./04-streaming/01-streaming-parser.md) (incremental `JSON.parser<T>(...)` with path selection).

## Signature reference

| Call | Result | Failure behavior |
| --- | --- | --- |
| `JSON.parse<T>(text)` | `T` | Type argument required (bare call is `CP3208`); malformed JSON or runtime shape mismatch throws a catchable error |
| `JSON.parseFileSync<T>(path)` | `T` | Type argument required (`CP3208`); throws on read failure, malformed JSON, or shape mismatch (including a missing required field) |
| `JSON.parseFile<T>(path)` | `Promise<T>` | Type argument required (`CP3208`); rejects with the same class of error on read/parse/shape failure |
| `JSON.stringify(value, replacer?, space?)` | JSON text as `string` | Unsupported values follow the serializer's runtime rules (chapter 02) |
| `JSON.stringifyToFileSync(path, value)` | `undefined` | Overwrites the file; throws on write error |
| `JSON.stringifyToFile(path, value)` | `Promise<undefined>` | Overwrites the file; rejects on write error |
| `JSON.verify<T>(text)` | `bool` | Type argument required (`CP3208`); never throws — `false` on malformed JSON, a duplicate key, or a shape mismatch |
| `JSON.parser<T>(onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers each top-level value (path `"$"`) to `onValue` |
| `JSON.parser<T>(path, onValue)` | `StreamParser` handle | Type argument required (`CP3208`); delivers values matching `path` (e.g. `"$.*"`, `"$.data.*"`) |
| `parser.write(chunk)` | `undefined` | `chunk` is `string \| Buffer`; throws synchronously (`ParseError`) when the chunk completes a malformed or mistyped value — that value never reaches the callback, and the parser is dead afterwards |
| `parser.end()` | `undefined` | Flushes a trailing scalar; throws synchronously if input is truncated |

Use a callback to replace individual values or a `string[]` to select object properties. The third argument controls indentation.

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
console.log(JSON.stringify({ retries: settings.retries, endpoint: settings.endpoint }));
console.log(JSON.verify<Settings>('{"retries":"three"}')); // false — shape mismatch, no throw
```

Expected output:

```text
https://api.example.com 6
{"retries":3,"endpoint":"https://api.example.com"}
false
```

## Next steps

[Parsing typed JSON](./01-parsing/01-parse-typed-json.md) explains how the declared result type affects validation. The [file system](../04-fs/) chapter describes how to read the original text when an application needs access to it before decoding.
