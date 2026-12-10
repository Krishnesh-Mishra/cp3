---
title: "Enums"
---
## What this lesson covers

An **enum** gives names to a fixed set of choices. Instead of scattering magic numbers or stray strings through a program — "is the state `2`, or was it `1`?" — you declare the set once, and the compiler watches over every use. This lesson teaches declaring enums, their number-backed and string-backed forms, the strict rules CP3 applies, and when an enum is the wrong tool.

## The words in plain language

- An **enumeration** (shortened to **enum**) is a named, closed list of choices: every possible value is written down in the declaration, and no others exist.
- A **member** is one choice in the list: `North` is a member of `Direction`.
- The **backing value** is what a member actually is underneath: a number (`0`, `1`, …) or a string (`"ready"`). CP3 keeps one backing kind per enum — mixing is a compile error.
- A **literal** is a value written directly in code, like `0` or `"ready"`.

## Declaring and using an enum

```ts
import console from "std/console";

enum Direction {
  North,
  South,
  East,
  West,
}

const heading: Direction = Direction.North;
console.log(heading); // 0 — the backing number
console.log(`${heading === Direction.North}`); // true
```

Use the enum type at API boundaries (`heading: Direction`). That single habit stops unrelated numbers and strings from being passed where a direction is expected — a plain `0` cannot be assigned to a `Direction` variable; the compiler rejects it. Names are part of the protection: the checker knows the member list, so a typo like `Direction.Northh` is a compile error that suggests the real members.

## Number-backed enums: automatic and explicit values

With no initialisers, members auto-number from `0`, each one more than the previous. A member may also carry a **constant expression** — a number literal, a signed or bitwise-not constant (`-5`, `~2`), arithmetic over constants (`1 + 1`, `2 * 3`), or a reference to an **earlier** member of the same enum. Anything the compiler cannot evaluate at compile time (a variable, a function call) is rejected.

```ts
import console from "std/console";

enum Color {
  Red = 1,
  Green = 1 + 1, // 2
  Blue = 2 * 3, // 6
  Crimson = Red, // 1 — links to an earlier member
}

enum Level {
  Low = 10,
  Mid, // 11 — auto-increments from the previous member
  High, // 12
}

console.log(`${Color.Green} ${Color.Blue} ${Level.High}`); // 2 6 12
```

Number-backed members behave as numbers in arithmetic and comparisons, and a number-backed enum value can be stored in a `number`:

```ts
enum Color { Red, Green, Blue }
enum Size { Small, Large }

const n: number = Color.Blue; // 2 — assignable to number
const total = Color.Green + Size.Large; // 2 — arithmetic across two enums is number arithmetic
const ordered = Color.Red < Color.Blue; // true
console.log(`${total} ${ordered} ${Color.Red === 0}`); // 2 true true
```

Note what is *not* allowed: the reverse direction. `const c: Color = 2;` is a compile error — a raw number never flows into an enum implicitly, and assigning a member of one enum to another enum's variable is likewise rejected. The enum boundary is one-way on purpose: the set of choices stays closed.

## String-backed enums

Every member carries a string literal, and every member must: a string-backed member has no number to inherit from, so a bare member after string members is a compile error. String-backed members are **not** numbers — arithmetic and relational operators over them are rejected, and they cannot be stored in a `number`.

```ts
import console from "std/console";

enum Status {
  Ready = "ready",
  Failed = "failed",
}

const s: Status = Status.Ready;
console.log(s); // ready — prints its string value
console.log(`${s === Status.Ready}`); // true
```

### The declaration rules, in one table

| Form | Result |
| --- | --- |
| Mixed number and string members in one enum | compile error (`CP3706`) |
| A member with no initialiser after a string-backed member | compile error (`CP3401`) |
| A member initialised with a non-constant expression | compile error (`CP3401`) |
| Unknown member (`Color.Chartreuse`) | compile error (`CP3305`, with the real members as suggestions) |
| A member of one enum assigned to another enum's variable | compile error (`CP3401`) |

## Printing

A number-backed member prints its integer; a string-backed member prints its string. Template interpolation shows the same values:

```ts
import console from "std/console";

enum Color { Red, Green, Blue }
console.log(Color.Green); // 1
console.log(`${Color.Green}`); // 1

enum Status { Ready = "ready", Failed = "failed" }
console.log(`${Status.Failed}`); // failed
```

## Using enums in `switch`

Enums are designed for switching — the checker knows the member set:

```ts
import console from "std/console";

enum Status {
  Ready = "ready",
  Failed = "failed",
}

function label(s: Status): string {
  switch (s) {
    case Status.Ready:
      return "all good";
    case Status.Failed:
      return "needs attention";
  }
}

console.log(label(Status.Ready)); // all good
```

(Switch itself — fall-through, `default`, scopes — is taught in [Switch](/language/03-control-flow/01-conditions-and-loops/01-conditions/02-switch).)

## When to use an enum — and when not to

- **Use an enum** when the values form a closed named set *and* the backing representation is useful: a state machine's states, a priority level, a direction. The compiler then guarantees exhaustiveness at switches and rejects stray literals at boundaries.
- **Consider a string union instead** when the public contract is exactly a handful of text literals and nothing more. Know CP3's quirk, though: a union of all-string-literals currently behaves as plain `string` at assignability sites (`"a" | "b"` accepts any string) — so the enum's closed set is the stronger guarantee today. (The type-level details belong to [Types and inference](/language/01-variables-and-bindings/02-types/).)
- **Do not use an enum** when each choice carries its own fields or behaviour. That is a class hierarchy's job ([Classes and interfaces](./02-classes-and-interfaces/index.md)).

## Arithmetic results and enum assignment

Number-backed enum arithmetic deliberately goes through plain `number` semantics (including for members of *different* enums), but assignment stays nominal: the arithmetic result is a `number`, never an enum member, so it cannot flow back into an enum variable without an explicit, checked conversion point in your own code. This keeps "the set of choices is closed" true even after arithmetic enters the picture.

## Recap

1. An enum is a closed, named set of choices with one backing kind: number or string.
2. Numbers auto-increment, accept constant expressions and earlier-member links, and behave as numbers — but raw numbers cannot be assigned *into* an enum.
3. Strings must all be present, print as themselves, and refuse arithmetic.
4. Mixed backing, bare members after strings, non-constant initialisers, and unknown members are all compile errors.

Next chapter: [Arrays, in depth](./04-arrays/index.md) — or jump ahead to [Generics](/language/05-generics/01-generics) when you are ready to write code that works for any element type.
