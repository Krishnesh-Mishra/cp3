---
title: Literal Types
---
## What this lesson covers

Sometimes the honest kind of a value is not "any text" but "*this* text, or *that* one". A **literal type** names specific values as a kind. This lesson teaches literal unions, the `as const` assertion that freezes a literal's exact shape, and enum names used as types. Enum *declaration* syntax in full lives in [Enums](/language/05-values-and-objects/objects/07-enums); this lesson covers what an enum name means as an annotation.

## The words in plain language

- A **literal type** is a kind made of specific values: `"a" | "b"` means "the text `a`, or the text `b` — nothing else".
- A **literal union** joins several literal types of one family with `|`. CP3 judges such a union against its base family at assignability sites: `"a" | "b"` is checked as text, and `1 | 2` as numbers — the literal members ride along as the precise set where the checker keeps them (annotations, parameters, alias definitions).
- An **enum** is a closed, named set of constants declared once (`enum Color { Red, Green, Blue }`). The enum's *name* is then a kind: `let c: Color = Color.Green;` accepts only members of that set.
- **`as const`** is an assertion written after a literal: `{ a: "hello" } as const`. It tells the checker "keep every literal kind exactly as written" instead of widening — and, as a consequence, treats the value as readonly-like (writes are rejected).

## The core pattern

```ts
import console from "std/console";

type T = "a" | "b";
const t: T = "a";

function f(x: T): string { return x; }

console.log(t);
console.log(f("a"));
```

Expected output:

```text
a
a
```

A literal-union alias works as an annotation and as a parameter kind, checked member by member. Passing `"c"` where `T` is expected is a type mismatch — the kind is the closed set, not all text.

## `as const`: keeping the exact shape

```ts
const x = { a: "hello" } as const;
const keys: keyof typeof x = "a";
console.log(x.a);
console.log(keys);
```

Expected output:

```text
hello
a
```

1. Without `as const`, `x.a` would widen to plain `string`. With it, the checker retains the exact literal shape, so `keyof typeof x` — "the field names of `x`'s kind" — is the literal union `"a"`, and annotating `keys` with it accepts `"a"` and nothing else.
2. Writes through an `as const` value are rejected (`CP3625`, the as-const mutation diagnostic): `x.a = "other";` does not compile. The value behaves readonly-like, like a `const` binding extended to its fields.
3. Type queries (`typeof`, `keyof`, indexed access) are generics-chapter machinery; this page notes them so the spellings are no longer unfamiliar when they appear there — see [Generics](/language/09-advanced-types/06-utility-types-and-type-queries).

## Enums as types

```ts
import console from "std/console";

enum Color { Red, Green, Blue }

let c = Color.Green;
if (c === Color.Green) { console.log("green"); }
console.log(`${Color.Red} ${Color.Green} ${Color.Blue}`);
```

Expected output:

```text
green
0 1 2
```

- Unassigned members count upward from `0`: `Red` is `0`, `Green` is `1`, `Blue` is `2`. Explicit values (including negatives and very large integers) are written with `=`, in the declaration syntax taught in [Enums](/language/05-values-and-objects/objects/07-enums).
- A number-backed enum member *is* a number value for printing and comparison: `${Color.Green}` prints `1`, and `c === Color.Green` compares by value.
- The enum name is an annotation kind: `let s: Status = Status.Active;` (string-backed enums included — see the enums page for backing rules and mixed-backing rejection).

## Classes and interfaces, one clarifying paragraph

Interfaces (previous lesson) are checklists; classes are runtime objects with construction and behaviour. Both can be named in annotations, and a class instance can satisfy an interface it matches field-by-field. Which tool to reach for — and the inheritance/implementation rules — are taught in [Classes and interfaces](/language/05-values-and-objects/objects). From the types seat, remember only: a class name in an annotation means *instances of that class*, while an interface name means *any value satisfying the checklist*.

## Common pitfalls

- **Expecting `"a" | "b"` to behave like a closed runtime check everywhere.** It is a compile-time kind; at assignability sites CP3 judges it as its base family. Runtime validation of outside data is a parse/validate step, not an annotation.
- **Writing computed template text as a literal type.** `` `a-${x}` `` is a run-time string, never an annotation. Write the union of the concrete texts, or `string`.
- **Mutating an `as const` value.** It is readonly-like by design (`CP3625`); build a new object instead.
- **Assuming enum members are their names.** Number-backed members print and compare as their numbers (`0`, `1`, `2`, or the explicit values assigned to them).

## Recap

- Literal types (`"a" | "b"`) name closed sets of values, usable in annotations and parameters.
- `as const` preserves exact literal shapes (feeding `keyof typeof`) and rejects writes through the value.
- An enum name is a kind accepting exactly its members; unassigned number-backed members count from `0`.

Next: [Retired type names](/language/03-data-types/04-rejected-type-names) — the three spellings CP3 rejects, and their replacements.
