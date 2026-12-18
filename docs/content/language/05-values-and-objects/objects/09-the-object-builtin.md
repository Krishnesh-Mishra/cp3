---
title: The Object Built-in
---
## What this lesson covers

**`Object`** is an ambient namespace — no import needed — with questions and operations over statically shaped objects: listing fields, merging objects with `assign`, testing sameness with `is`, and the freeze/seal family. This page is the complete verified `Object.*` surface; the checker recognizes exactly fifteen members, and anything else on `Object` is an unknown-member error (`CP3305`, with candidate names offered).

## The words in plain language

- **`Object.*`** operates on object literals and class instances *with statically known shapes*. CP3 objects have no runtime property table, so every `Object` member result is computed from the known fields — there is no reflection over unknown fields.
- To **freeze** an object is to mark it read-only: fields can no longer be assigned, and the object is also sealed and non-extensible. To **seal** is the lighter marking: no new fields, but existing fields stay writable. To **prevent extensions** is lighter still: only new fields are refused.

## `Object` statics: the complete verified surface

| Member | Signature (essence) | Semantics |
| --- | --- | --- |
| `Object.keys` | `keys(o): string[]` | Field names of a statically known shape, in field order |
| `Object.values` | `values(o): V[]` | Field values; `V` is the unified field kind (optional fields contribute their `\| undefined`) |
| `Object.entries` | `entries(o): [string, V][]` | `[name, value]` pairs, in field order |
| `Object.assign` | `assign(target, ...sources)` | Copies fields from every source into the target and returns it; `null`/`undefined` sources are ignored. A *fresh literal* target gains a merged shape (later sources win per key); a *reused binding* target keeps its declared shape — adding a brand-new field to it is an error (use spread `{...t, ...u}` to build a new shape) |
| `Object.is` | `is(a, b): bool` | Same-value equality with two twists: `NaN` equals `NaN`, and `-0` is not `+0`. References compare by identity; strings/booleans by value |
| `Object.freeze` | `freeze(o): typeof o` | Marks `o` frozen (which implies sealed and non-extensible); returns `o` itself |
| `Object.seal` | `seal(o): typeof o` | Marks non-extensible and fields non-configurable; writable fields stay writable; returns `o` |
| `Object.preventExtensions` | `preventExtensions(o): typeof o` | Marks non-extensible only; returns `o` |
| `Object.isFrozen` | `isFrozen(o): bool` | True when frozen (frozen ⇒ sealed ⇒ non-extensible) |
| `Object.isSealed` | `isSealed(o): bool` | True when sealed or frozen |
| `Object.isExtensible` | `isExtensible(o): bool` | False when frozen, sealed, or prevented |
| `Object.getPrototypeOf` | `getPrototypeOf(o): null` | Always `null` — CP3 objects have no prototype chain |
| `Object.setPrototypeOf` | `setPrototypeOf(o, null)` | Only `null` is accepted as the prototype argument; returns `o` |
| `Object.fromEntries` | `fromEntries(entries): Map<string, V>` | Builds the canonical `Map<string, V>` (the `Record<string, V>` kind) from `[key, value]` pairs; keys must be strings, pairs must be pairs |
| `Object.groupBy` | `groupBy(list, keyFn): Map<string, T[]>` | Groups items by the callback's *string* key (the canonical `Record<string, T[]>`); non-string keys belong to `Map.groupBy` |

Honest limits, pinned in code and tests. Freezing is **shallow**: nested values are unaffected, so `Object.freeze(outer)` does not freeze `outer.inner`. Questions, however, can be asked deeply and through variables: `Object.isFrozen(Object.freeze(outer).inner)` reports the inner object's own frozen state, and `isFrozen(o)` on a variable consults the runtime registry. What is *not* tracked through a variable is write enforcement: `Object.assign(Object.freeze(o), ...)` in the direct syntactic form throws a catchable error at run time ("Cannot assign to read only property of frozen object"), while assigning through an alias variable is not tracked. Treat the freeze family as a labelled intent with runtime checks on the direct forms, not as a safety proof. `Record<string, V>` canonicalizes to `Map<string, V>` everywhere (see [Collections](/standard-library/12-collections)).

```ts
import console from "std/console";

const o = { a: 1, b: 2 };
console.log(Object.keys(o).join(","));
console.log(Object.values(o).join(","));
console.log(`${Object.is(NaN, NaN)} ${Object.is(0, -0)}`);
```

Expected output:

```text
a,b
1,2
true false
```

Three more members earn their keep daily. `Object.assign` with a *fresh literal* target builds a merged shape (later sources win per key); `Object.fromEntries` turns pairs into the canonical `Map` (the same value `Record<string, V>` names); `Object.groupBy` sorts a list into labelled piles by a callback's string key:

```ts
import console from "std/console";

const merged = Object.assign({}, { a: 1 }, { b: 2 });
console.log(Object.keys(merged).join(","));

const table = Object.fromEntries([["x", 10], ["y", 20]]);
console.log(`${table.get("x")}`);

const readings = [
  { kind: "temp", v: 21 },
  { kind: "temp", v: 22 },
  { kind: "hum", v: 40 },
];
const grouped = Object.groupBy(readings, (r) => r.kind);
console.log(`${grouped.get("temp")?.length}`);
```

Expected output:

```text
a,b
10
2
```

Note the shape rule from the table in action: merging into a reused binding keeps its declared shape (a brand-new field is an error -- build a new object with spread instead), while the fresh `{}` target above gains the merged shape. An empty entries list for `fromEntries` cannot infer its value kind; annotate a typed entries variable instead.

## Deep copies: `structuredClone`

`Object.assign` and spread copy the top level only: nested objects inside are shared with the original. When you need a fully independent copy, the ambient `structuredClone(value)` deep-copies the value and returns it at the argument's kind — primitives, text, lists, records, class instances, and structures built from them are copied into fresh storage that later mutation cannot reach back through. It is taught with copying in [Copying Values with structuredClone](/language/05-values-and-objects/objects/08-copying-values-with-structuredclone).

## Recap

- `Object.*` is a closed fifteen-member surface over statically known shapes; unknown members are `CP3305` with candidates.
- Freeze/seal *queries* work through variables and on nested values; freeze itself is shallow, and *write* enforcement is limited to the direct syntactic forms — intent, not proof.
- `assign` into a fresh literal builds a merged shape; into a reused binding it keeps the declared shape.
- For deep copies, use `structuredClone`; for shallow copies, use spread or `assign`.
