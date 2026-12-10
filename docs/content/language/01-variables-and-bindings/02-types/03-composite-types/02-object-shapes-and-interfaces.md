---
title: "Object shapes and interfaces"
---
## What this lesson covers

Many values are records: a name *and* an age *and* a city, bundled together. The kind that describes such a bundle is an **object shape** — a fixed list of field names and their kinds. This lesson teaches how to spell shapes (inline and as named **interfaces**), which fields are required or optional, when extra fields are rejected, and the one place an index signature works.

## The words in plain language

- A **shape** (or object type) is a checklist of fields: "`id` must be a `number`, `name` must be text". A value satisfies the shape when it has every required field with the right kind.
- A **field** is one named slot in the bundle: `name` in `{ name: "Ada", age: 36 }`.
- An **interface** is a shape with a reusable name: `interface Person { name: string; age?: number; }` can then be written anywhere a kind is needed, instead of repeating the checklist.
- An **optional field** is marked `?` (`age?: number`): the field may be absent. When present, it must have the stated kind. Reading an optional field yields a value that may be `undefined` — handle that case (see [Type narrowing](../02-inference-and-unions/03-type-narrowing.md)).
- An **index signature** (`[name: string]: T`) says "any string-named field holds a `T`" — a wildcard instead of a fixed checklist. Where it works in CP3 is spelled out below; it is narrower than in TypeScript.

## The core pattern

```ts
import console from "std/console";

interface UserSummary {
  id: number;
  name: string;
}

const user: UserSummary = { id: 7, name: "Ada" };

console.log(`${user.id}: ${user.name}`);
```

Expected output:

```text
7: Ada
```

The annotation `UserSummary` checks the literal field by field: both required fields present, both with the right kinds. The same checklist may also be written inline as an object type:

```ts
let point: { x: number, y: number } = { x: 1, y: 2 };
```

Inline shapes and named interfaces are the same kind of promise; interfaces give the promise a name that can be reused across functions and files.

## Extra fields: fresh literals checked strictly, variables loosely

One rule is worth stating explicitly: **freshness matters**.

```ts
interface SomeType { id: number; value: number[]; }

// ERROR: fresh literal with an extra field the shape does not declare
// let bad: SomeType = { id: 123, value: [1], extra: true };

// OK: the same object built into a variable first loses its "freshness",
// and extra fields beyond the shape are tolerated
let viaVariable = { id: 123, value: [1], extra: true };
let good: SomeType = viaVariable;
```

The compiler rejects extra fields only on a *fresh literal* written directly against the annotation (an **excess property** check) — because a misspelled field name in a literal is almost always a defect that should be caught. A value that already exists as a variable keeps its wider shape and may be assigned where a narrower shape is expected, as long as every required field matches. Both behaviours are pinned by tests (`exact_object_ok`, `excess_property_error`, `excess_via_variable_ok`).

## Index signatures: interfaces yes, inline object types no

This distinction is CP3-specific and worth stating once, precisely:

- An **interface** may carry an index signature, as in the typed-event-bus pattern used by `EventEmitter<Events>` (see [Global builtins](../../../99-global-builtins/03-timers-events-and-parallel.md)):

```ts
interface Events {
  [name: string]: (m: { id: number, text: string }) => undefined;
}
```

Member access through the index resolves to the index value kind, and any string event name is accepted by the bus.

- An **inline object type** carrying an index signature (`let d: { [key: string]: number } = {};`) is *accepted as a spelling* by the parser and checker — assignments into it would honour the index kind — but a binding actually declared with that open shape is then rejected at code generation (`CP3401`, "no C++ spelling"), because an open-ended record has no fixed native representation. The suite pins this exact error.

- Plain object values have no runtime property table at all: `d["b"] = 2;` where `d` is `{ a: 1 }` is rejected, because `b` is not a field of the known shape. For dynamic key/value data, use a `Map<K, V>` collection (see [Collections](/standard-library/12-collections)) — that is the supported home for open-ended keys.

## Shapes are not classes (one paragraph)

An interface is a *checklist the compiler enforces*; it creates no runtime object and no behaviour. A class (taught in [Classes and interfaces](/language/04-values-and-objects/02-classes-and-interfaces)) is a runtime thing with identity, construction, and methods. A plain object literal can satisfy an interface without being a class instance of anything. When a function parameter is annotated with an interface, callers may pass object literals, class instances, or variables — anything whose fields satisfy the checklist.

## Related lessons

- Building, spreading, and merging object *values*: [Arrays and objects](/language/04-values-and-objects/01-arrays-and-objects).
- Generic shapes and type-level queries over shapes (`keyof`, indexed access `T[K]`, utility types): [Generics](/language/05-generics/01-generics).
- Whether a shape's fields may be *changed* after creation is the [Mutability](../../03-mutability.md) lesson — a shape check alone never freezes anything.

## Common pitfalls

- **Assuming extra literal fields are fine.** On a fresh literal they are an error; fix the field name or extend the shape deliberately.
- **Reading an optional field as always present.** `age?: number` means reads may be `undefined`; guard before arithmetic (narrowing lesson).
- **Reaching for an inline index signature to hold dynamic data.** It will not lower to a runnable binding; use `Map<string, T>` (or an interface index signature where the dictionary pattern is the point, as with event maps).
- **Indexing a fixed-shape object with a new key.** `d["b"] = 2` on `{ a: 1 }` is rejected — shapes are closed.

## Recap

- A shape is a field checklist; an interface names one for reuse. `?` marks a field that may be absent.
- Fresh literals are excess-property checked; pre-existing variables are checked structurally.
- Index signatures work on interfaces (event maps); inline open shapes have no runnable representation — use `Map` for dynamic keys.

Next lesson: [Function types and aliases](./03-function-types-and-aliases.md).
