---
title: "Inference and annotation"
---
## What this lesson covers

When must a variable's kind (its **annotation**) be written explicitly, and when does the compiler infer it (**inference**)? This lesson teaches both, the exact moment inference locks a binding's kind, and the special defaulting rule for bare integer literals in a `"native"` package.

## The words in plain language

- **Inference**: the compiler reads the first value and records the kind. `let count = 4;` infers `count: number`.
- **Annotation**: the kind written explicitly: `let count: number = 4;`.
- **Widening**: turning a *specific* literal kind into its general family kind. The literal `4` is momentarily "the number 4"; widening records only `number`. Widening is why `let count = 4; count = 5;` works — the binding stores the family kind, not the single literal.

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

Every binding inferred its kind from its first value — `number`, `string`, `boolean` — and every later assignment was checked against that kind. The governing sentence is: **inference saves typing the note; it never removes the note.** `message = 42;` on the next line would be a type mismatch error, even though nobody ever wrote `: string`.

## When inference has nothing to work from, annotate

Inference needs evidence. Annotate when the evidence is missing or ambiguous:

```ts
let values: number[] = [];
let selected: string | undefined = undefined;
let later: number;
```

1. `[]` — an empty list contains no elements, so no element kind can be inferred. `number[]` supplies it.
2. `= undefined` with no annotation would infer the narrow kind `undefined` alone — the binding could then never be assigned a string. The union annotation records the intended story: "text, when it arrives".
3. `let later: number;` — no initializer at all. The annotation is the only evidence for the kind. (What value such a binding holds before assignment is covered in [Scope and initialization](../../04-scope-and-initialization.md); where "not yet" is a state the program must read, annotate the union — `number | undefined` — instead.)

Function boundaries are the other place annotations earn their keep. A parameter or result annotation is a contract other code compiles against; the [Functions chapter](../../../02-functions/01-functions-and-closures/01-declaring-and-calling.md) teaches signatures in full.

## Un-annotated literal bindings in native mode

In a `"native"` package (see [Native types](../../../07-native-types/00-overview.md)) there is no `number`, so a bare integer literal cannot infer `number`. Instead, an un-annotated binding whose initializer is a plain integer literal widens through fixed widths until the literal fits:

| Literal | Infers |
| --- | --- |
| `8080`, `-5` | `i32` |
| `9223372036854775807` (i64 max) | `i64` |
| `18446744073709551615` (u64 max) | `u64` |
| Beyond u64, up to `170141183460469231731687303715884105727` | `i128` |
| Beyond i128, up to u128 max | `u128` |
| Does not fit `u128` | Compile error (`CP3401`) |

The fit check reads the literal's exact source spelling (decimal, `0x`, `0b`, `0o`, `_` separators, optional sign), so 64/128-bit boundaries initialise exactly — `18446744073709551615` exceeds a double's exact range yet still fits `u64`. Float literals default to `f64`; `f32` is reachable only through an annotation. In a `"typescript"` package (the default) every integer literal stays `number`: there is no native defaulting at all.

Two boundaries of the rule, stated plainly:

- The native default applies to the **binding**. Array elements and object fields keep their declared element/property kind.
- The default applies to **plain literals**. A ternary or `if` join that mixes in a `number` (for example `cond ? parseInt(s) : 8080`, where `parseInt` returns `number`) is a `number`, not a widened integer — convert at the boundary with `parseTo<u16>(...)` where the narrow width is required. `parseInt`/`parseFloat` are `"typescript"`-mode globals only; they do not exist in native mode (see [Numbers, text, and conversions](../../../99-global-builtins/01-numbers-text-and-conversions.md)).

## Literals retained for type queries

A `const` binding with a literal initializer *keeps* its literal kind for type queries (`typeof name` in type position), even though ordinary reads widen to the family kind. That is what makes `const keys: keyof typeof x = "a";` work after `const x = { a: "hello" } as const;`. Type queries (`typeof`, `keyof`, indexed access `T[K]`) are taught with generics in [Utility types and type queries](/language/05-generics/01-generics/03-utility-types-and-type-queries); here, the literal evidence is retained where it is useful and widened elsewhere.

## Common mistakes

- **Reading inference as dynamism.** It is the opposite: the kind is fixed at declaration.
- **Leaving an empty list un-annotated.** Write the element kind: `string[]`.
- **Annotating `undefined` alone for a "will be set later" name.** Annotate the union (`string | undefined`) so later assignments type-check.
- **In native mode, assuming `const port = 8080;` is a `number`.** It is an `i32`; arithmetic with a `u64` value then needs an explicit `parseTo` conversion — no implicit numeric conversions exist there.

## Recap

- Inference records a kind from the first value; the kind then guards every assignment.
- Annotate when there is no initializer, no elements to infer from, or a deliberate union.
- In `"native"` packages, bare integer literals widen `i32 → i64 → u64 → i128 → u128` until they fit; in `"typescript"` packages they stay `number`.

Next lesson: [Nullable and union types](./02-nullable-and-union-types.md).
