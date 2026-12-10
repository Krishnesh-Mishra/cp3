---
title: "Object shapes and interfaces"
---
Object literal types can describe a fixed set of known properties, and interfaces and type aliases give those shapes names so they can be reused in parameters, return values, and class contracts. Interfaces and object type literals also accept index signatures — `[name: string]: T` and `[n: number]: T`:

```ts
interface Headers {
  [name: string]: string;
}
```

Member access through an index signature resolves to the index value type, and an object literal missing declared properties but carrying an index signature accepts extra properties. CP3 does not offer index signatures on arbitrary classes or arbitrary dynamic records; model a key/value dictionary with the supported `Map<K, V>` collection when keys are fully dynamic.

```ts
interface UserSummary {
  id: number;
  name: string;
}

function label(user: UserSummary): string {
  return `${user.id}: ${user.name}`;
}
```

A shape check does not mean the runtime object is deeply immutable. Mutability and reference behavior depend on the declaration and value kind, not just on the interface name.
