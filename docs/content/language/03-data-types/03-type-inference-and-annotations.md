---
title: Type Inference and Annotations
---
## What this lesson covers

When must a variable's kind (its **annotation**) be written explicitly, and when does the compiler infer it (**inference**)? This lesson teaches both, the exact moment inference locks a binding's kind, and the special defaulting rule for bare integer literals in a `"native"` package.

## The words in plain language

- **Inference**: the compiler reads the first value and records the kind. `let count = 4;` infers `count: i32`.
- **Annotation**: the kind written explicitly: `let count: i32 = 4;`.
- **Widening**: turning a *specific* literal kind into its general family kind. The literal `4` first has a precise value; inference records its native type. Widening is why `let count = 4; count = 5;` works — the binding stores the family kind, not the single literal.

## The core pattern

```ts
import console from "std/console";

let count = 4;
let message = "ok";
let active = true;

count = 5;
message = "done";
active = false;

console.log(`${count} ${message} ${active}`);
```

Expected output:

```text
5 done false
```

Every binding inferred its kind from its first value — `i32`, `string`, `bool` — and every later assignment was checked against that kind. The governing sentence is: **inference saves typing the note; it never removes the note.** `message = 42;` on the next line would be a type mismatch error, even though nobody ever wrote `: string`.

## When inference has nothing to work from, annotate

Inference needs evidence. Annotate when the evidence is missing or ambiguous:

```ts
let values: i32[] = [];
let selected: string | undefined = undefined;
let later: i32;
```

1. `[]` — an empty list contains no elements, so no element kind can be inferred. The annotation supplies it: `i32[]`, here.
2. `= undefined` with no annotation would infer the narrow kind `undefined` alone — the binding could then never be assigned a string. The union annotation records the intended story: "text, when it arrives".
3. `let later: i32;` — no initializer at all. The annotation is the only evidence for the kind. (What value such a binding holds before assignment is covered in [Scope and initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization); where "not yet" is a state the program must read, annotate the union — `i32 | undefined` — instead.)

Function boundaries are the other place annotations earn their keep. A parameter or result annotation is a contract other code compiles against; the [Functions chapter](/language/10-functions-and-closures/01-declaring-and-calling-functions) teaches signatures in full.

## Unannotated integer literals

An unconstrained integer literal widens through fixed widths until it fits exactly:

| Literal | Inferred type |
| --- | --- |
| `8080`, `-5` | `i32` |
| `9223372036854775807` | `i64` |
| `18446744073709551615` | `u64` |
| Larger values through the signed 128-bit range | `i128` |
| Larger values through the unsigned 128-bit range | `u128` |
| Values that do not fit `u128` | Compile error (`CP3401`) |

The compiler reads the literal's exact source spelling, including hexadecimal, binary, octal, and digit separators. Fractional literals default to `f64`. Context can select a narrower or wider type, as in `const port: u16 = 8080`.

An integer binding and a floating-point binding therefore have different division behavior. Annotate with `f64` when fractional division is intended. Mixed numeric types require an explicit checked conversion.

Array elements and object fields use their declared element or property types. A `const` binding with a literal initializer retains literal information for type queries such as `typeof name` in type position.

## Literals retained for type queries

A `const` binding with a literal initializer *keeps* its literal kind for type queries (`typeof name` in type position), even though ordinary reads widen to the family kind. That is what makes `const keys: keyof typeof x = "a";` work after `const x = { a: "hello" } as const;`. Type queries (`typeof`, `keyof`, indexed access `T[K]`) are taught with generics in [Utility types and type queries](/language/12-advanced-types/06-utility-types-and-type-queries); here, the literal evidence is retained where it is useful and widened elsewhere.

## Common mistakes

- **Reading inference as dynamism.** It is the opposite: the kind is fixed at declaration.
- **Leaving an empty list un-annotated.** Write the element kind: `string[]`.
- **Annotating `undefined` alone for a "will be set later" name.** Annotate the union (`string | undefined`) so later assignments type-check.
- **Assuming `const port = 8080;` is floating-point.** It infers `i32`. Convert explicitly before combining it with a `u64` value.

## Recap

- Inference records a kind from the first value; the kind then guards every assignment.
- Annotate when there is no initializer, no elements to infer from, or a deliberate union.
- Bare integer literals widen `i32 → i64 → u64 → i128 → u128` until they fit exactly.

Next lesson: [Nullable and union types](/language/12-advanced-types/01-nullable-and-union-types).
