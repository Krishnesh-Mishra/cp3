---
title: Object
---
An *object* is a value with named fields of statically known shape, as in `{ name: "Ada", age: 36 }`. `Object` is the built-in namespace of static helpers for such values: enumerating fields, copying and merging objects, equality testing, and modification flags.

No import is required; the namespace is always available. The full treatment is in the [arrays and objects guide](/language/04-values-and-objects/01-arrays-and-objects) and the [global builtins chapter](/language/99-global-builtins); this page is a lookup table. Plain objects have only statically known fields: there is no runtime property table and no prototype chain (the prototype is always `null`; see below).

## Listing the fields

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Object.keys` | `Object.keys(object: object): string[]` | An object whose fields are known in advance | `string[]` | The field names, in the order they were written. |
| `Object.values` | `Object.values(object: object): V[]` | An object with known fields | `V[]` | The field values, in field order (`V` is the unified kind of the fields; an optional field contributes its `\| undefined`). |
| `Object.entries` | `Object.entries(object: object): [string, V][]` | An object with known fields | `[string, V][]` | Field name and value pairs, in field order. |
| `Object.fromEntries` | `Object.fromEntries(entries: [string, V][]): Map<string, V>` | A list of name/value pairs | `Map<string, V>` | Builds a lookup table (`Map`) out of the pairs. Keys must be text, and each entry must be a pair. An empty entries literal cannot infer the value kind and is an error — use a typed entries variable. This is also what the type `Record<string, V>` means. |
| `Object.groupBy` | `Object.groupBy(list: T[], callback: (item: T, index: number, array: T[]) => string): Map<string, T[]>` | A list, and a function picking a text label for each item (it may declare the item, its index, and/or the whole list) | `Map<string, T[]>` | Sorts the items into labelled piles and returns a lookup table of piles: one pile per label. For non-text labels use `Map.groupBy` — see [collections](./collections.md). |

## Copying and merging

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Object.assign` | `Object.assign(target, ...sources): target` | A target object, then one or more source objects | The target | Copies every field from each source into the target, later sources winning on field clashes, and hands back the target. `null`/`undefined` sources are skipped. |

The behaviour of `Object.assign` depends on the target:

- If the target is a **fresh** object written at the call site (`Object.assign({ a: 1 }, other)`), the result is a new merged object; its fields are the union, in the order written.
- If the target is an **existing variable**, it is changed in place and keeps its original shape — a source carrying a brand-new field is rejected at compile time. For building new shapes, `{ ...t, ...u }` (spread) is usually clearer.

Marking an object frozen (next section) only truly guards the direct spelling `Object.assign(Object.freeze(o), …)`; a frozen object reached through a variable is not checked.

## Is it the same value?

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Object.is` | `Object.is(a, b): boolean` | Two values of any kind | `boolean` | The strictest "are these the same?" test: `NaN` counts as the same as `NaN`, `-0` counts as different from `+0`, text and true/false compare by content, and objects compare by identity (same box, or it is a no). |

## Restricting modification

These three are flags that the checker records for the value passed as argument (on a primitive, the value is returned unchanged); they are **not** deep: nested values remain unfrozen and changeable.

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Object.freeze` | `Object.freeze(o: T): T` | An object | The same object | Marks it fully protected from modification: no field changes, additions or removals. The strongest restriction. |
| `Object.seal` | `Object.seal(o: T): T` | An object | The same object | Marks it so existing fields cannot be added or removed, but their values can still be changed. |
| `Object.preventExtensions` | `Object.preventExtensions(o: T): T` | An object | The same object | Marks it so no new fields can be added; existing fields stay fully changeable. The lightest lock. |
| `Object.isFrozen` | `Object.isFrozen(o: T): boolean` | An object | `boolean` | Yes if it was frozen with `Object.freeze`. |
| `Object.isSealed` | `Object.isSealed(o: T): boolean` | An object | `boolean` | Yes if it was sealed — frozen counts as sealed too. |
| `Object.isExtensible` | `Object.isExtensible(o: T): boolean` | An object | `boolean` | Yes if new fields may still be added (that is, none of the three locks above was applied). |

## The prototype question (there is none)

JavaScript objects inherit from a "prototype" parent object. CP3 objects do not have one — these two helpers exist so familiar code keeps working, and both are deliberately boring:

| Name | Signature | Parameters | Returns | What it does |
| --- | --- | --- | --- | --- |
| `Object.getPrototypeOf` | `Object.getPrototypeOf(o: T): null` | An object with known fields | `null` | Always `null` — there is no parent object to hand back. |
| `Object.setPrototypeOf` | `Object.setPrototypeOf(o: T, proto: null): T` | An object, and `null` | The same object | Accepts only `null` and gives the object back unchanged. Anything else is a compile error. |

## Object literals and spread, briefly

- `{ ...base, y: 3 }` copies the known fields of `base` into a new object and adds or overrides `y`. It is a shallow copy: objects nested inside are still shared, not cloned.
- Fields can only be read by the names written in the type. For truly free-form keys (any text → value), use `Map<string, V>` — plain objects reject made-up subscripts. (`Map`/`Record` subscripts do work — see [collections](./collections.md).)
- `for...in` over a plain object is rejected (`CP3805`); use `Object.keys(...)` and loop over the names instead.

## Related pages

- [Global builtins chapter](/language/99-global-builtins) — the full `Object.*` story
- [Collections](./collections.md) — `Map`, `Set`, `Object.fromEntries`, `Object.groupBy`
- [Arrays and objects guide](/language/04-values-and-objects/01-arrays-and-objects)
