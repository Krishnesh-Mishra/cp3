---
title: Unions and type expressions
---
## What this chapter covers

The type system beyond single kinds: **union types** (`A | B` — "one of these kinds"), **nullable types** (adding `| undefined` or `| null`), **type narrowing** (proving which union member you hold, line by line), **heterogeneous unions** (mixing native kinds, with explicit acknowledgement), **function types and type aliases** (describing callables and naming reusable kinds), **literal types** (kinds made of specific values), and the **utility types** with type-level queries (`keyof`, `T[K]`, type-position `typeof`).

Read [Data Types](/language/03-data-types) first: inference, annotations, and the two "nothing" values are assumed here.

## The words in plain language

- A **union** (`A | B`) means "one of these kinds". `f64 | undefined` means "a number, or nothing yet". The vertical bar is pronounced "or".
- **Nullability** is only ever what you write: `T | undefined` admits `undefined` and refuses `null`; the two nothings never substitute for each other.
- **Narrowing** is what happens after a check: inside `if (maybe !== undefined) { ... }`, the compiler knows `maybe` is present there. Guards that narrow include `typeof` tests, `===`/`!==` against `null`/`undefined`, truthiness of identifiers and members, assignment, and typed-event-emitter guard calls. Calls and `await` can invalidate a mutable variable's narrowing; a `const` snapshot survives.
- A **type alias** (`type Pair = [f64, f64];`) is a nickname for a kind. Aliases expand at every use — there is no nominal distinction — and they hoist within their block.
- A **function type** such as `(n: f64) => f64` describes a callable by its parameter and result kinds.
- A **literal type** (`"a" | "b"`) names specific values as the whole kind: a closed set the checker enforces.
- A **utility type** (`Partial<T>`, `Record<K, V>`, …) is a built-in generic alias that derives one kind from another.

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

Inference saves typing the note; it never removes the note — later assignments are still checked against the recorded kind.

## The map of this chapter

- [Nullable and Union Types](/language/09-advanced-types/01-nullable-and-union-types) — spelling "or" types, optional parameters, optional chaining (`?.`), and the nullish fallback (`??`).
- [Type Narrowing](/language/09-advanced-types/02-type-narrowing) — how a proven check ("it is not `undefined` here") permits a union value to be used safely on the next line, and what invalidates the proof.
- [Heterogeneous Unions and Arrays](/language/09-advanced-types/03-heterogeneous-unions-and-arrays) — unions mixing several non-nullish native kinds or widths, acknowledged explicitly (`@allowPerfCost`), guarded by exact-name `typeof`.
- [Function Types and Type Aliases](/language/09-advanced-types/04-function-types-and-aliases) — describing a function as a kind, generic aliases, `as const`, and giving any kind a reusable nickname with `type`.
- [Literal Types](/language/09-advanced-types/05-literal-types) — kinds made of specific values (`"a" | "b"`), closed-set checking, and `as const` keeping literals literal.
- [Utility Types and Type Queries](/language/09-advanced-types/06-utility-types-and-type-queries) — the eleven built-in utilities (`Partial`, `Pick`, `Omit`, `Record`, `Parameters`, `ReturnType`, `Awaited`, …), `keyof T`, `T[K]`, and type-position `typeof`.

## Recap

- A union records the possibilities; only an included nothing (`undefined` or `null`) may be used without a guard.
- Narrowing is the compiler's proof, line by line, that one case is the present one.
- Aliases and literal unions name reusable or closed sets of possibilities; utility types derive kinds from kinds.

Next lesson: [Nullable and Union Types](/language/09-advanced-types/01-nullable-and-union-types).
