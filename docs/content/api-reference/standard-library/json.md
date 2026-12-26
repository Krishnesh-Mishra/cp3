---
title: "JSON"
---

`std/json` reads and writes JSON text. Supply the result type when decoding. The compiler infers the input type when encoding.

```ts
import JSON from "std/json";

interface Reading {
  sensor: string;
  count: i32;
}

const reading = JSON.parse<Reading>('{"sensor":"A","count":12}');
const text = JSON.stringify({ sensor: reading.sensor, count: reading.count });
```

## Reading and validating

| Call | Result | Behavior |
| --- | --- | --- |
| `JSON.parse<T>(text)` | `T` | Decodes a string and checks the resulting value against `T`. |
| `JSON.verify<T>(text)` | `bool` | Returns `false` for malformed JSON, duplicate keys or a shape mismatch. |
| `JSON.parseFileSync<T>(path)` | `T` | Reads and decodes the file before returning. Read or parse errors throw. |
| `JSON.parseFile<T>(path)` | `Promise<T>` | Resolves with the decoded value or rejects on failure. |

The type argument is required ([CP3208](../error-codes/20-syntax/cp3208.md)). Field names are case sensitive. In the example, a missing `count` field fails validation. A fractional number for `i32` produces a `SyntaxError` and an integer outside its range produces a `RangeError`. Use `parse` in a `try` block when you need the value and the error details. Calling `verify` and then `parse` processes the same input twice.

## Writing

| Call | Result | Behavior |
| --- | --- | --- |
| `JSON.stringify(value, replacer?, space?)` | `string` | Encodes a value as compact text by default. |
| `JSON.stringifyToFileSync(path, value)` | `undefined` | Overwrites the file. A write failure throws. |
| `JSON.stringifyToFile(path, value)` | `Promise<undefined>` | Overwrites the file and rejects on failure. |

The example builds a record with explicit fields from the decoded interface. Use this form to choose the properties exposed by your application. Native integers retain their exact decimal digits. Non-finite floating-point values encode as `null`.

A `string[]` replacer selects property names at each level. A callback receives the key and current value. Return the replacement value, or `undefined` to omit an object property. The root key is `""`. A numeric `space` sets the number of spaces per level and a string sets the indentation text.

```ts
const summary = JSON.stringify({ sensor: reading.sensor, count: reading.count }, ["sensor"]);
const formatted = JSON.stringify({ sensor: reading.sensor, count: reading.count }, undefined, 2);
```

## Incremental input

`JSON.parser<T>(onValue)` selects the root value. `JSON.parser<T>(path, onValue)` selects matching values within the input. For example, `"$.readings.*"` delivers each element of the `readings` array to the callback as a separate `T`.

1. Feed the handle with `write(chunk)` using a string or `Buffer`. Callbacks for completed values run before `write` returns.
2. Call `end()` after the final chunk. It completes a trailing scalar and reports truncated input.
3. Handle errors around both calls. An invalid value ends parsing and never reaches the callback. Previously delivered values remain available to the application.

See [JSON](/standard-library/09-json/) for file operations, streaming paths and validation examples.
