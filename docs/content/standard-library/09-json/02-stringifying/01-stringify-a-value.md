---
title: "Stringifying a value"
---
## `JSON.stringify(value)`

Serializes a supported CP3 value to a JSON string:

```ts
const text = JSON.stringify({ name: "Ada", active: true });
```

The result can be written as text or sent over a network. Handle values that cannot be represented in JSON explicitly; do not assume that arbitrary class instances serialize every field automatically.

## Serialization is not an object dump

JSON has a restricted data model: null, booleans, numbers, strings, arrays, and objects with string keys. CP3 runtime values such as functions, class instances, maps, sets, buffers, and closures are not automatically guaranteed to serialize as a useful domain representation.

Convert non-JSON values into explicit JSON-compatible records first. This makes the stored format stable and avoids exposing internal runtime details as an accidental wire protocol.
