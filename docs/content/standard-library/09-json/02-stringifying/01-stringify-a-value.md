---
title: "Stringifying a value"
---

`JSON.stringify` encodes a CP3 value as a string. The result contains JSON syntax, including the quotes and escape sequences required for strings.

```ts
import JSON from "std/json";
import console from "std/console";

const text = JSON.stringify({ name: "Ada", active: true });
console.log(text);
```

```text
{"name":"Ada","active":true}
```

## Choose a representation

| Input | JSON representation |
| --- | --- |
| `bool`, `null` | `true`, `false` or `null` |
| Integer | Decimal digits preserving the integer value |
| Floating point | A JSON number for finite values, `null` for `NaN` or infinity |
| String | Quoted text with escapes for quotes, backslashes and control characters |
| Array | An ordered sequence of encoded elements |
| Object with known fields | An object whose property names are strings |

Choose a representation for values outside this model. For example, convert a date to a string with [`toISOString`](../../08-date/), or convert binary data to text with `toBase64()`. A callback has no JSON representation.

## Encode selected fields

An application can use an interface to describe its internal data and a separate record to define the stored fields. The record below contains two of the three fields in `User`.

```ts
import console from "std/console";
import JSON from "std/json";

interface User {
  id: string;
  name: string;
  active: bool;
}

function encode(user: User): string {
  return JSON.stringify({ id: user.id, name: user.name });
}

const ada: User = { id: "u1", name: "Ada", active: true };
console.log(encode(ada));
```

```text
{"id":"u1","name":"Ada"}
```

The object literal gives the serializer a set of fields it can determine at compile time. A reader expecting a required `active` field would reject this document. Give the reader a type that describes the serialized record.

[Selecting properties and formatting JSON](./02-replacer-and-space-options.md) covers the optional arguments.
