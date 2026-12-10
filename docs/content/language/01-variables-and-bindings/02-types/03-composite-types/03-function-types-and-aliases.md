---
title: "Function types and aliases"
---
## What this lesson covers

Functions themselves have kinds. When a value could be "a function taking a number and returning text", CP3 spells that kind as a **function type**. This lesson teaches function-type spellings, **type aliases** (nicknames for any kind), and where each belongs. How functions are *declared and called* is the [Functions chapter](../../../02-functions/01-functions-and-closures/index.md); this page is about describing them as types.

## The words in plain language

- A **function type** describes a callable shape: the kinds of its parameters, then `=>`, then the kind of its result. `(n: number) => number` means "callable with one number, produces a number".
- A **type alias** is a nickname for a kind, declared with `type Name = Kind;`. It creates no runtime value — it is purely a shorter, clearer spelling the checker expands wherever used. In other words: an alias is a label for a type, the same trick a binding plays for values.
- A **generic alias** is an alias with its own type parameters: `type Pair<T> = [T, T];` means "a pair of two equal kinds".

## The core pattern

```ts
import console from "std/console";

type Num = number;
type NumList = Num[];
type MaybeNum = Num | undefined;

let a: Num = 1;
let b: NumList = [1, 2, 3];
let c: MaybeNum = 4;
let d: MaybeNum = undefined;

console.log(a);
console.log(b[2]);
console.log(c);
console.log(d);
```

Expected output:

```text
1
3
4
undefined
```

Aliases compose exactly like the kinds they name: `NumList` is `number[]` because `Num` is `number`; `MaybeNum` admits both `4` and `undefined`. Two properties worth knowing:

1. **An alias is not a new nominal kind.** `Num` and `number` are fully interchangeable — no wrapper, no conversion, no runtime trace. (Contrast with a class, which *is* a distinct nominal kind.)
2. **Aliases are hoisted.** A `type` declared later in the same block can be used earlier: `let early: Later = 5;` followed by `type Later = number;` compiles and prints `5`. Declaration order does not matter for type names.

## Function types, in shapes and parameters

```ts
interface Formatter {
  format(value: number): string;
}

interface Handler {
  onEvent: (str: string) => undefined;
}

function apply(f: (n: number) => number, x: number): number {
  return f(x);
}
```

Expected behaviour (from the test suite): `apply((n) => n + 1, 5)` is `6` — the solution to "apply a number-to-number function" needs no annotation on the arrow, because the parameter's function type `(n: number) => number` tells the checker how to read `(n) => n + 1`. That guidance is called **contextual typing**; the [Functions chapter](../../../02-functions/01-functions-and-closures/03-arrow-functions.md) teaches it with running code.

Two spellings for the same idea appear above, and both are normal:

- Method-style in an interface: `format(value: number): string;`
- Property-style with an arrow type: `onEvent: (str: string) => undefined;`

Parameters and results in a function type are checked at call sites and return statements exactly as for a named function. Optional parameters, rest parameters, generics, and `async` each add their own rules, taught in the [Functions chapter](../../../02-functions/01-functions-and-closures/02-parameters.md) and [05-async-functions.md](../../../02-functions/01-functions-and-closures/05-async-functions.md).

## Generic aliases, briefly

```ts
type Pair<T> = [T, T];
type WithDefault<T = number> = { value: T };
```

A generic alias is used by supplying type arguments: `Pair<string>` is `[string, string]`. Type parameters may carry an `extends` constraint ("`T` must be at least this kind") and a `=` default ("use `number` when none is given"), with the same semantics as on generic functions. Violating a constraint at a use site is diagnostic `CP3412`. The full generic machinery — constraints, inference of type arguments, utility types — is its own chapter: [Generics](/language/05-generics/01-generics).

## `as const` and readonly-like kinds

An `as const` assertion on an object or array literal preserves literal kinds instead of widening them, giving the value a readonly-like shape: writes through it are rejected (`CP3625`). Its natural partner is the `keyof typeof` query shown in [Literal types and enums](./04-literal-types-and-enums.md). Separately, `Readonly<T>` as a utility type produces a distinct readonly-labelled shape whose *write* rejection is a member-assignment concern; both are generics-chapter territory.

## Common pitfalls

- **Expecting an alias to create a distinct, stricter kind.** It does not; `type UserId = number;` is `number` with a better name. For a distinct nominal kind, declare a class or enum.
- **Writing the alias after its first use and assuming failure.** Type declarations hoist within their block — order is free.
- **Annotating every callback by hand.** Where a parameter already carries a function type, let contextual typing read the arrow; annotate when the intended shape is not inferable from context.
- **Confusing a function type with a function value.** `(n: number) => number` in an annotation is a *kind*; `(n: number): number => n * 2` in code is a *value* of that kind. (The second spelling is an arrow function — [Functions chapter](../../../02-functions/01-functions-and-closures/03-arrow-functions.md).)

## Recap

- A function type `(params) => result` describes any callable with that shape; arrows are checked against it contextually.
- `type Name = Kind;` nicknames a kind with no runtime effect and no nominal distinction; aliases hoist within their block.
- Generic aliases add `<T>`, `extends` limits, and `=` defaults; details live in the generics chapter.

Next lesson: [Literal types and enums](./04-literal-types-and-enums.md).
