---
title: Generic Constraints and Defaults
---
## What this lesson covers

Two decorations on a type parameter: a **constraint** (`<T extends Shape>`) limits which kinds may fill the placeholder, and a **default** (`<T = f64>`) says what fills it when a use site writes nothing. Together they let a generic body rely on specific abilities without giving up generality.

## The words in plain language

- A **constraint** is a bound written with `extends`: `<T extends Shape>` means "T may be any kind that satisfies the `Shape` contract".
- To **satisfy** a constraint means a kind actually provides everything the bound requires (fields and methods, checked structurally).
- A **default** is a fallback kind written with `=`: `<T = f64>` means "when no argument is written, T is number".
- **Instantiation** is a use site filling placeholders (`areaOf(new Sq())`, `new Box<f64>(5)`); constraints are checked *there*.

## Constraints with `extends`

Inside a constrained generic, the body may freely use everything the bound promises — that is the entire point:

```ts
import console from "std/console";

interface Shape {
  area(): f64;
}

function areaOf<T extends Shape>(s: T): f64 {
  return s.area(); // legal: the constraint guarantees area()
}

class Square {
  area(): f64 {
    return 4;
  }
}

console.log(`${areaOf(new Square())}`); // 4
```

An **unconstrained** `<T>` promises nothing: calling `s.area()` inside on a bare `T` is a compile error, because the checker cannot know `T` has that method. The constraint is how you state "my body depends on this ability".

Instantiation that violates the bound is rejected at the call site:

```ts
interface Shape {
  area(): f64;
}

function areaOf<T extends Shape>(s: T): f64 {
  return s.area();
}

// areaOf(5); // compile error (CP3412): f64 does not satisfy Shape
```

(The classic corpus forms `constraint_violation_error`, `constraint_field_access`, and `constraint_describe` all pin this behaviour.) Constraints also apply to generic classes and interfaces, and to parameters used inside them.

## Defaults with `=`

```ts
import console from "std/console";

type WithDefault<T = f64> = { value: T };

const a: WithDefault = { value: 3 }; // T filled by the default: f64
const b: WithDefault<string> = { value: "x" }; // explicit beats default
console.log(`${a.value} ${b.value}`); // 3 x
```

Rules, all verified in the checker:

- A default may appear **without** a constraint: `<T = f64>` is fine.
- A default may mention **earlier** parameters, and is substituted accordingly: `<T, U extends T = T>` fills `U` with whatever `T` became.
- Defaults apply when the use site omits the argument — including class instantiation: `new Box()` (no arguments, no field default) behaves as `new Box<undefined>()`; too *many* arguments remain an error (`CP3418`).

```ts
import console from "std/console";

class Box<T = string> {
  value: T | undefined = undefined;
}

const named = new Box(); // T = string, from the default
named.value = "text";
console.log(`${named.value}`); // text
const counted = new Box<f64>(); // explicit override
counted.value = 12;
console.log(`${counted.value}`); // 12
```

## Combining constraint and default

Both decorations can stack on one parameter, in the order `extends` then `=`: `<T extends Shape = Circle>` means "T must satisfy Shape; if unstated, T is Circle". A default must itself satisfy its own constraint — the checker verifies that too.

## One combined example

```ts
import console from "std/console";

interface Named {
  name: string;
}

function greet<T extends Named>(v: T): string {
  return `hi ${v.name}`; // .name is guaranteed by the constraint
}

class Person {
  constructor(public name: string) {}
}

type Holder<K extends string = string, V = f64> = { key: K; value: V };

const h: Holder = { key: "k", value: 1 };
console.log(greet(new Person("Ada"))); // hi Ada
console.log(`${h.key}:${h.value}`); // k:1
```

## Choosing: constraint, default, or neither

| Need | Write |
| --- | --- |
| Body uses a specific member (`s.area()`), any otherwise | `<T extends Shape>` |
| Use sites usually omit the argument | `<T = f64>` |
| Both | `<T extends Shape = Circle>` |
| Pure pass-through (`identity<T>`) | `<T>` — no decorations |

State the constraint that the body actually depends on — no more (over-constraining rejects valid kinds), no less (the body will not type-check). Prefer defaults for the overwhelmingly common filling.

## Common pitfalls

1. **Using a member on an unconstrained `T`** — compile error by design. Add the `extends` bound the body needs.
2. **Expecting JavaScript-style duck typing** — a kind that merely "has the method at run time" still must structurally satisfy the bound at the instantiation site.
3. **A default that violates its own constraint** — rejected; the default is itself checked.
4. **Writing more arguments than declared** — `CP3418`, defaults or not.

## Constraints are structural

Because constraints are structural, two unrelated kinds can both satisfy one bound, and a generic constrained by an interface accepts classes, object literals, and imported types alike — as long as the members line up at the instantiation. There is no nominal "implements-only" gate for constraints; `implements` is for classes making the promise loudly, a constraint is for generic signatures demanding it quietly. (Conditional/mapped types that would compute constraints do not exist in CP3 — see [Utility types](/language/12-advanced-types/06-utility-types-and-type-queries) for the fixed set that does.)

## Recap

- `<T extends Bound>` lets the body use the bound's members; violations are `CP3412` at the instantiation site.
- `<T = Default>` fills omitted arguments; defaults may reference earlier parameters and need no constraint.
- Both stack: `extends` first, then `=`. Excess arguments are `CP3418` regardless.

Next lesson: [Utility Types and Type Queries](/language/12-advanced-types/06-utility-types-and-type-queries) — transforming shapes and asking questions about types, all at compile time.
