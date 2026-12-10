---
title: "Interfaces and shapes"
---
## What this lesson covers

How to state a **contract** — "anything used here must provide these fields and methods" — and have the compiler enforce it: **interfaces**, `implements` on classes, structural object shapes, imported interfaces, and `readonly`.

## The words in plain language

- A **shape** is a list of required properties and their kinds: "has a `name` that is a string; has a `display()` that returns a string".
- An **interface** is a named shape. Naming it lets many declarations share one contract.
- To **implement** an interface is to promise, in a class declaration, "instances of me satisfy this shape". The checker verifies the promise and rejects missing or mismatched members.
- **Structural** means matching is decided by *what members exist*, not by *which declaration produced the value*. An object literal, a class instance, or a class from another module can all satisfy the same interface if their members line up.
- `readonly` on a property means "may be set at birth (in a literal or constructor), never reassigned afterwards" — the checker rejects later writes.

## Declaring an interface and implementing it

```ts
import console from "std/console";

interface Named {
  name: string;
  display(): string;
}

class Person implements Named {
  name: string;

  constructor(name: string) {
    this.name = name;
  }

  display(): string {
    return this.name;
  }
}

const p = new Person("Ada");
console.log(p.display()); // Ada
```

If `Person` omitted `display`, or declared it returning a `number`, the `implements Named` clause itself would be a compile error (`CP3701` names the missing member). The promise is checked at the class declaration — once — so every use site can trust it.

A class may implement **several** interfaces (`implements A, B`): that, not multiple inheritance, is how CP3 composes behaviours.

## Object literals and structural shapes

An object literal can satisfy an interface directly — no class required:

```ts
import console from "std/console";

interface Named {
  name: string;
  display(): string;
}

const anon: Named = {
  name: "Bo",
  display: () => "Bo",
};
console.log(anon.display()); // Bo
```

Because matching is structural, a value *produced elsewhere* (stored in a variable first, returned from a function) is checked by its members: it fits if it has at least the required properties with compatible kinds. Fresh literals get the extra strictness of the *excess property check* (a property the shape does not declare is flagged in a fresh literal, catching typos at the construction site); a value that has already passed through a variable may carry additional properties without complaint. Missing properties are always errors, wherever the literal appears.

Inline shapes work too — an annotation need not name an interface:

```ts
function render(point: { x: number; y: number }): string {
  return `${point.x},${point.y}`;
}

console.log(render({ x: 1, y: 2 })); // 1,2
```

## Interfaces across modules

An interface declared and exported in one file works in annotation and conformance positions in another — the importer's compiler re-registers the declaration from the dependency:

```ts
// shapes.cp3
// export interface Point { x: number; y: number }

// main.cp3
import console from "std/console";
// import { Point } from "./shapes.cp3";

interface Point {
  x: number;
  y: number;
}

const p: Point = { x: 1, y: 2 };
console.log(`${p.x + p.y}`); // 3
```

The same applies to imported classes, aliases, and enums in annotation positions — see [Modules and exports](/language/06-modules-and-errors/01-modules) for the import mechanics.

## Optional and `readonly` members

```ts
import console from "std/console";

interface Item {
  name: string;
  note?: string; // optional: may be absent; reads as string | undefined
  readonly id: number; // set at birth, never reassigned
}

const it: Item = { name: "pen", id: 7 };
console.log(`${it.id} ${it.note}`); // 7 undefined
// it.id = 8; // compile error — readonly
if (it.note !== undefined) {
  console.log(it.note.length);
}
```

Optional members (`note?: string`) may be omitted in literals; when read, they yield `string | undefined`, so the checker requires a narrowing test before you use the value (see [Narrowing](/language/03-control-flow/01-conditions-and-loops/01-conditions/01-if-else-and-narrowing)).

## Index signatures on shapes

Interfaces and object type literals may carry an index signature — `[name: string]: T` (any string-named property is a `T`) or `[n: number]: T`. Member access then resolves to the index value type, and literals with extra properties are accepted *if* they match the index type. This is the shape-level tool for "a record of numbers"; a run-time `Map` is the collection-level tool when keys are truly dynamic ([Arrays and object literals](../01-arrays-and-objects.md)).

```ts
interface ScoreTable {
  [name: string]: number;
}

const table: ScoreTable = { ada: 9, bo: 4 };
console.log(`${table["bo"]}`); // 4
```

## Interface vs class vs shape: choosing

| Your situation | Tool |
| --- | --- |
| "These values must offer these members" (a contract other code relies on) | `interface` + `implements`/annotation |
| "A bundle of data with behaviour, made by one recipe" | `class` |
| "A plain bundle, checked once at this spot" | inline shape annotation `{ a: T; … }` |
| "Open-ended key→value data at run time" | `Map<K, V>` (or an index-signature shape for pure typing) |

Inheritance (`extends`) and interface implementation are different axes: `extends` reuses a base's *implementation and layout*; `implements` promises a *contract* while owing nothing about layout. CP3 supports both, one base class at most, many interfaces.

## Recap

1. An interface is a named structural contract; `implements` is verified at the class declaration (`CP3701` for missing/mismatched members).
2. Object literals and values from anywhere satisfy an interface by having the required members; fresh literals also get excess-property checks.
3. Optional members read as `T | undefined` (narrow before use); `readonly` members cannot be reassigned after birth.
4. Index signatures describe open shapes; imported interfaces work across module boundaries.

Next chapter: [Arrays, in depth](../04-arrays/index.md) — the full operation-by-operation tour of the array toolbox.
