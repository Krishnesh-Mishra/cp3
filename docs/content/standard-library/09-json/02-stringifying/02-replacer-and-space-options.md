---
title: "Selecting properties and formatting JSON"
---

`JSON.stringify(value, replacer?, space?)` returns JSON text. The second argument determines which properties appear and which values they contain. The third controls indentation.

## Select properties by name

An array of names limits the output to the selected fields. This is useful when the stored object contains more information than a response requires.

```ts
import JSON from "std/json";
import console from "std/console";

const account = { id: "u1", name: "Ada", active: true };
console.log(JSON.stringify(account, ["id", "name"]));
```

```text
{"id":"u1","name":"Ada"}
```

The list applies at each level. When a selected property contains an object, include the names you want to retain inside that object as well.

## Transform a value during serialization

A callback receives the key and the current value. The first call represents the root and has an empty key. Return the current value to retain it, a different value to replace it or `undefined` to omit an object property.

```ts
const selected = JSON.stringify(account, (key, value) => {
  if (key === "active") {
    return undefined;
  }
  return value;
});
```

Here the original `account` still has an `active` property. Only the serialized representation changes.

## Indent nested values

A numeric `space` sets the number of spaces per level. A string such as `"\t"` supplies the indentation text. Supply `undefined` in the second position to retain all fields.

```ts
console.log(JSON.stringify(account, undefined, 2));
```

```text
{
  "id": "u1",
  "name": "Ada",
  "active": true
}
```

Omit `space` for a compact representation. Both layouts decode to the same value. To write formatted JSON to disk, pass the resulting string to [a file writer](/standard-library/04-fs/01-reading-and-writing).
