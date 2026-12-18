---
title: Objects and Custom Types
---
## What this chapter covers

Values with structure: **object literals** (bundles of named fields written on the spot), **object shapes and interfaces** (the checklists those bundles are checked against), **classes** (recipes for making bundles with behaviour attached — fields, constructors, methods, accessors, inheritance), **enums** (named closed sets of choices), and the `Object` built-in plus `structuredClone` for copying.

## The words in plain language

- An **object** is a bundle of named values. Each name is a **property** (also called a **field** when you talk about classes) with its own value: a `user` object might have a `name` property holding `"Asha"` and an `active` property holding `true`.
- An **object literal** is an object written out on the spot, in braces: `{ name: "Asha", active: true }`. "Literal" means "written literally, here".
- A **shape** is the list of property names and their kinds that an object is expected to have. An **interface** is a named shape you can reuse.
- A **class** is a recipe for making such bundles again and again, with methods attached; each made bundle is an **instance**, and `this` means the instance at hand.
- A **reference** is a handle pointing at an object. Copying a reference copies the handle, not the object — two names can **alias** the same underlying object.

```ts
import console from "std/console";

const user = { name: "Asha", active: true };
const scores: f64[] = [8, 10, 9];

console.log(`${scores.length} ${user.name} ${user.active}`);
```

Expected output:

```text
3 Asha true
```

## What a class is, in plain words

An object literal is a bundle of labelled values with no behaviour attached. A **class** is a *recipe* for making such bundles again and again — with the behaviour attached:

- A **class** is the recipe: field names with their types, plus methods.
- A **field** is a named storage slot on every instance (`value` on a Counter).
- A **method** is a function that belongs to the class; it runs with a particular instance in hand.
- `this` inside a method means "the instance I am currently working on".
- `new Counter(0)` runs the recipe once and hands back a fresh instance.

```ts
import console from "std/console";

class Counter {
  value: f64;

  constructor(initial: f64) {
    this.value = initial;
  }

  increment(): f64 {
    this.value = this.value + 1;
    return this.value;
  }
}

const counter = new Counter(0);
console.log(`${counter.increment()}`); // 1
console.log(`${counter.increment()}`); // 2
```

An **interface**, by contrast, is a *promise* rather than a recipe: "any value used here must have these fields and methods".

One storage fact, stated once: `new C()` creates a reference-shaped instance. Two names holding the same instance observe each other's changes — the same aliasing rule as arrays and object literals (see [Object Literals and Aliasing](/language/05-values-and-objects/objects/01-object-literals)).

## The map of this chapter

- [Object Literals and Aliasing](/language/05-values-and-objects/objects/01-object-literals) — bundles written on the spot, checking literals against a shape, spread, and the aliasing rule that governs arrays and objects alike.
- [Object Shapes and Interfaces](/language/05-values-and-objects/objects/02-object-shapes-and-interfaces) — the type-level view: required and optional (`?`) fields, extra-field rules, and index signatures for open shapes.
- [Class Fields and Constructors](/language/05-values-and-objects/objects/03-classes-fields-and-constructors) — declaring fields, initialisers, the constructor, optional fields, definite assignment, and constructor parameter properties.
- [Class Methods, Accessors, and Statics](/language/05-values-and-objects/objects/04-class-methods-accessors-and-statics) — methods and `this`, getters/setters, `static` members and static blocks, and privacy with `private` and `#name`.
- [Class Inheritance and Abstract Classes](/language/05-values-and-objects/objects/05-class-inheritance-and-abstract-classes) — `extends`, overriding (and the `override` keyword), `super.method()`, the `super(...)` constructor contract, `instanceof`, and abstract classes.
- [Interfaces and implements](/language/05-values-and-objects/objects/06-interfaces-and-implements) — `implements`, structural object shapes, imported interfaces, and what `readonly` does and does not enforce.
- [Enums](/language/05-values-and-objects/objects/07-enums) — naming a fixed set of choices once, number-backed or string-backed, so stray numbers and strings cannot sneak in where only those choices belong.
- [Copying Values with structuredClone](/language/05-values-and-objects/objects/08-copying-values-with-structuredclone) — deep copies versus shallow copies, and when each is the right tool.
- [The Object Built-in](/language/05-values-and-objects/objects/09-the-object-builtin) — the fifteen-member `Object.*` surface: `keys`/`values`/`entries`, `assign`, `is`, freeze/seal, `fromEntries`, `groupBy`.

Numbered rows and text have their own subchapters: [Arrays](/language/05-values-and-objects/arrays) and [Strings](/language/05-values-and-objects/strings). Lookup tables (`Map`, `Set`, and the other collections) are standard-library types — import them from `std/collections`; see the [Collections chapter](/standard-library/12-collections).

## Recap

- Objects are labelled bundles; shapes and interfaces check them; classes are reusable recipes for objects with behaviour.
- Aliasing: names copy handles, not contents — `const` protects the name, not the insides.
- Enums close a set of choices down to exactly the members you declared.

Next lesson: [Object Literals and Aliasing](/language/05-values-and-objects/objects/01-object-literals).
