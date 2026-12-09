---
title: JSON
---
# JSON

`std/json` provides JSON parsing and serialization through its default namespace. Bind the import as `JSON` — the compiler recognizes the `JSON` namespace identifier:

```ts
import JSON from "std/json";
```

JSON is a data interchange format, not a general object snapshot. Values that are not part of the JSON data model require deliberate conversion before serialization.

## `JSON.stringify(value)`

Serializes a supported CP3 value to a JSON string:

```ts
const text = JSON.stringify({ name: "Ada", active: true });
```

The result can be written as text or sent over a network. Handle values that cannot be represented in JSON explicitly; do not assume that arbitrary class instances serialize every field automatically.

## File-oriented helpers

```ts
const settings = JSON.parseFileSync<Settings>("./settings.json");
const settingsAsync = await JSON.parseFile<Settings>("./settings.json");
JSON.stringifyToFileSync("./out.json", result);
await JSON.stringifyToFile("./out.json", result);
const ok = JSON.verify<Settings>(text);
```

`parseFileSync` / `parseFile` read and parse exactly like `JSON.parse<T>` on the file's text — the same type-argument rules (inline objects, interfaces, primitives and primitive arrays), the same runtime shape validation, the same duplicate-key and missing/extra-key semantics. A missing or unreadable file, invalid JSON, or a shape mismatch all throw the same error class `JSON.parse<T>` uses (the `fs` read error is boxed into it as well). `parseFile` rejects the promise on the same class; await or try/catch it as usual.

`stringifyToFileSync` / `stringifyToFile` serialize with the same rules as `stringify(value)` and then **overwrite** the destination file (raw write, no append); they take no type argument and throw on a write error.

`verify<T>(text)` runs the exact same checker as `JSON.parse<T>` — same inline-`T` and interface rules, same required/optional and extra-key semantics, duplicate keys and malformed text included — but never throws: it returns `boolean`. A missing or mistyped required field is a `false`, not an exception; keys match case-sensitively and every duplicate key in the text makes the check fail.

## Streaming parsing

`JSON.parser<T>(...)` creates a push parser for input that arrives in chunks — NDJSON over a socket, a large array read from disk, or any text too big (or simply too incremental) to hold in one string. Feed chunks with `write(chunk)`; each value matching the parser's path is validated against `T` and delivered to the callback **synchronously, the moment it completes** — before the rest of the input has even arrived:

```ts
import JSON from "std/json";

interface Row { id: number; name: string; }

const parser = JSON.parser<Row>((row) => { console.log(row.name); });       // default path "$"
const byElement = JSON.parser<Row>("$.*", (row) => { console.log(row.id); }); // array elements
const nested = JSON.parser<Row>("$.data.*", (row) => { /* ... */ });          // array under key "data"

parser.write('{"id":1,"name":"Ada"}\n{"id":2,"na');  // chunks may split anywhere, incl. mid-token
parser.write('me":"Bo"}\n');
parser.end();   // flushes a trailing scalar; throws if the input is truncated
```

Chunk splits may fall anywhere — mid-string, mid-escape, mid-number. The second form takes a JSON-path first argument selecting which values are delivered; the one-argument form defaults to `"$"`:

- `"$"` — each top-level value (e.g. one `Row` per line of NDJSON)
- `"$.*"` — the elements of a top-level array
- `"$.data"` — the value of the top-level key `data`
- `"$.data.*"` — the elements of the array under key `data`
- general dotted segments with `*` wildcards, e.g. `"$.*.id"` selects the `id` member of every element of a top-level array

`write(chunk)` also accepts `Buffer` chunks, so files and sockets can be forwarded straight through:

```ts
const parser = JSON.parser<Row>("$.*", (row) => { console.log(row.id); });
const reader = fs.readFileStream("./rows.json");
reader.on("data", (chunk) => { parser.write(chunk); });
reader.on("end", () => { parser.end(); });
```

| Handle | Method | Input | Notes |
| --- | --- | --- | --- |
| `StreamParser` | `write(chunk)` | `string \| Buffer` | Feeds one chunk synchronously; matching values are delivered to the callback before `write` returns |
| `StreamParser` | `end()` | — | Flushes a trailing number/literal (which otherwise completes only at a delimiter), throws if the input ended mid-value, and returns nothing |

Error behavior matches `JSON.parse<T>`: per-value typed validation is identical (extra fields in a target value are ignored), and a failure throws a catchable `ParseError` **synchronously from the `write()`/`end()` call that completes the bad value** — the callback is not called for that value, but values already delivered stay delivered. The input syntax must be valid throughout, including regions the path skips (their shape is not checked), and duplicate keys anywhere throw. The parser is dead after any throw; do not reuse it.

Under the hood, an incremental scanner finds value boundaries as bytes arrive and hands each completed value's text to the existing simdjson-backed conversion used by `JSON.parse<T>`.

## `JSON.parse<T>(text)`

Parses JSON text and validates the decoded shape against the requested type:

```ts
interface Settings {
  retries: number;
  endpoint: string;
}

const settings = JSON.parse<Settings>(text);
```

Parsing malformed JSON fails. The type argument is enforced at runtime, not merely trusted as a compile-time assertion. Shape validation is structural: it checks expected members and value types, not application rules such as whether a URL is reachable or a number is within a business limit.

## Validate application constraints

After parsing, validate invariants that are not captured by the type:

```ts
if (settings.retries < 0) {
  throw new Error("retries must not be negative");
}
```

Treat external JSON as untrusted input. A successful parse only establishes syntactic validity and the supported requested shape.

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

## Typed parsing is runtime validation

`parse<T>` does more than tell the static checker what type you hope to receive: CP3 validates the parsed value against the requested structural shape and throws if the shape does not match. It does not validate business constraints such as numeric ranges, authorization, allowed URLs, or relationships between fields.

A type argument is required: bare `JSON.parse(text)` is a compile error (`CP3208`). Parse against a declared interface or an inline object annotation and then perform domain validation.

```ts
interface Job {
  id: string;
  priority: number;
}

const job = JSON.parse<Job>(input);
if (job.priority < 0) {
  throw new Error("priority cannot be negative");
}
```

Use a type shape that matches the actual payload. Avoid casting an unknown document to an expansive type just to suppress checks; a shape mismatch is an input error and should be handled intentionally.

## Serialization is not an object dump

JSON has a restricted data model: null, booleans, numbers, strings, arrays, and objects with string keys. CP3 runtime values such as functions, class instances, maps, sets, buffers, and closures are not automatically guaranteed to serialize as a useful domain representation.

Convert non-JSON values into explicit JSON-compatible records first. This makes the stored format stable and avoids exposing internal runtime details as an accidental wire protocol.

## Failure handling

Malformed text and a typed-shape mismatch are runtime failures, not compile-time diagnostics. Catch them where external input enters the program, attach context that helps identify the source, and do not silently replace invalid input with a plausible default. After parsing, validate constraints that are not part of structural typing.

## Related pages

- [File system](./04-fs.md) — `JSON.parseFile` / `stringifyToFile` ride the file API; `fs.readFileSync` is the raw text path
- [Cryptography](./10-crypto.md) — hashing and authenticating payloads before storage
