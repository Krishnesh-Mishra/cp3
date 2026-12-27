---
title: "Choosing a type"
---

A type annotation describes the values a declaration accepts and the operations its implementation can perform. Choose it from the information the caller supplies and the information the implementation needs.

## Describe the fields a function reads

A function that reads a name and a count can state that requirement as an interface.

```ts
interface Batch {
  name: string;
  count: i32;
}

function label(batch: Batch): string {
  return batch.name + ": " + String(batch.count);
}

const batch: Batch = { name: "samples", count: 12 };
const text = label(batch);
```

The annotation gives `12` its expected type, `i32`. The same rule applies to a literal passed directly to an `i32` parameter or assigned to an `i32` field. The literal must fit the destination type.

With `const n: f64 = 12`, the variable already has type `f64`. To use that variable in the object, write `count: parseTo<i32>(n)`. In VS Code, press **Ctrl+.** on the declaration and choose **Convert count with parseTo<i32>(n)**.

`label` needs a `string` for the name and an integer for the count. An `object` annotation does not declare either field. Use it only where the implementation can work without reading named members.

## Preserve a caller's type

When a function passes through a value, the result can depend on the input type. A type parameter expresses that relationship.

```ts
function identity<T>(value: T): T {
  return value;
}

const name = identity("station");
const enabled = identity(true);
```

Each call infers its own `T`. This lets the caller use the returned value with the same operations it could use on the input.

## Describe completion

Use `undefined` for a function that finishes without producing a result. The corresponding asynchronous return type is `Promise<undefined>`. A caller can still wait for completion and handle a rejection.

```ts
import console from "std/console";

function report(message: string): undefined {
  console.log(message);
}
```

If a function sometimes returns a result, include both possibilities. A caller receiving `Batch | undefined` must check for `undefined` before reading `count`.

## Check external input

Reading text from a file or a socket also requires a runtime check. `JSON.parse<Batch>(text)` checks the fields and their types during decoding. Validate any further requirements, such as a nonnegative count, before accepting the record.

See [Typed JSON](/standard-library/09-json/01-parsing/01-parse-typed-json), [Type narrowing](/language/09-advanced-types/02-type-narrowing) and [Fixing type errors](./05-fixing-type-errors.md).
