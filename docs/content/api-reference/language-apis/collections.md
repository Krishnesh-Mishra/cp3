---
title: "Collections and arrays"
---

`Map` and `Set` are named exports of [`std/collections`](../standard-library/collections.md). Their methods produce arrays that you can pass to functions, iterate over and sort independently of the collection.

## Read the entries

```ts
import { Map, Set } from "std/collections";
import console from "std/console";

const names = new Map<string, string>();
names.set("A", "north");
names.set("B", "south");
const active = new Set<string>();
active.add("A");

for (const id of names.keys()) {
  if (active.has(id)) {
    console.log(names.get(id));
  }
}
```

The program prints `north`. Each element of `names.keys()` is a string. The loop checks membership in `active` before looking up the corresponding name.

## Choose the array type

| Expression | Result |
| --- | --- |
| `map.keys()` | `K[]` |
| `map.values()` | `V[]` |
| `map.entries()` or `[...map]` | `[K, V][]` |
| `set.values()` or `[...set]` | `T[]` |

A call to `entries()` or `values()` takes a snapshot. Later insertions do not add items to that array. Assigning the collection itself to another binding shares the collection.

## Insertion order

Updating an existing map entry preserves the key's position. Deleting and inserting it again places it at the end. To display the keys in sorted order, sort the array returned by `keys()`.

[Object functions](./object.md) covers `Object.fromEntries` and `Object.groupBy`. The [collection reference](../standard-library/collections.md) lists constructors, lookup results and mutation methods.
