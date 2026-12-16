---
title: When the compiler works out the kind
---
## What this lesson covers

Often you do not write a value's kind at all -- the compiler works it out from the first value. Sometimes a value may be one of several kinds, or may be absent for now. This chapter covers that working-out, those "or" kinds, and how code proves which case it is in.

## The words in plain language

- **Inference** is the compiler reading the first value and recording its kind: `let count = 4;` infers `count` as `i32`.
- An **annotation** is the kind written out explicitly, as in `let selected: string | undefined = undefined;`.
- A **union** (`A | B`) means "one of these kinds". `f64 | undefined` means "a number, or nothing yet".
- **Narrowing** is what happens after a check: inside `if (maybe !== undefined) { ... }`, the compiler knows `maybe` is present there.
- `?.` reads through a possibly absent value safely, and `??` supplies a fallback only when the left side is `null` or `undefined`.

```ts
import console from "std/console";

let count = 4;
count = 5;

let maybe: f64 | undefined = undefined;
let withFallback = maybe ?? 0;

console.log(`${count} ${withFallback}`);
```

Expected output:

```text
5 0
```

Inference saves typing the note; it never removes the note -- later assignments are still checked against the recorded kind.

## The map of this chapter

- [Inference and annotation](./01-inference-and-annotation.md) -- when the compiler fills in the kind, when it must be written, and how integer literals widen.
- [Nullable and union types](./02-nullable-and-union-types.md) -- spelling "or" types, optional parameters, `?.`, and the `??` fallback.
- [Type narrowing](./03-type-narrowing.md) -- how a proven check lets a union value be used safely on the following lines.

## Recap

- Let inference work where the first value gives evidence; annotate empty, absent, or deliberately mixed cases.
- A union records the possibilities; only an included nothing (`undefined` or `null`) may be used.
- Narrowing is the compiler's proof, line by line, that one case is the present one.

Next lesson: [Inference and annotation](./01-inference-and-annotation.md).
