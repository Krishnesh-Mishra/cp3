---
title: "Classes and interfaces"
---
## What a class is, in plain words

An **object literal** (previous lesson) is a bundle of labelled values with no behaviour attached. A **class** is a *recipe* for making such bundles again and again — with the behaviour attached.

A class is a reusable definition: it specifies the fields every instance carries and the behaviour instances provide. Each object created from a class definition is an **instance**. In CP3:

- A **class** is the recipe: field names with their types, plus methods.
- A **field** is a named storage slot on every instance (`value` on a Counter).
- A **method** is a function that belongs to the class; it runs with a particular instance in hand.
- `this` inside a method means "the instance I am currently working on".
- `new Counter(0)` runs the recipe once and hands back a fresh instance.

```ts
import console from "std/console";

class Counter {
  value: number;

  constructor(initial: number) {
    this.value = initial;
  }

  increment(): number {
    this.value = this.value + 1;
    return this.value;
  }
}

const counter = new Counter(0);
console.log(`${counter.increment()}`); // 1
console.log(`${counter.increment()}`); // 2
```

An **interface**, by contrast, is a *promise* rather than a recipe: "any value used here must have these fields and methods". Interfaces and object shapes are covered in the last lesson of this chapter.

## The map of this chapter

| Lesson | What it teaches |
| --- | --- |
| [Fields and constructors](./01-fields-and-constructors.md) | Declaring fields, initialisers, the constructor, optional fields, fields that must be assigned, and constructor parameter properties |
| [Methods, accessors, and statics](./02-methods-accessors-and-statics.md) | Methods and `this`, getters/setters, `static` members and static blocks, and privacy with `private` and `#name` |
| [Inheritance and abstract classes](./03-inheritance-and-abstract.md) | `extends`, overriding, `super.method()`, `instanceof`, and abstract classes |
| [Interfaces and shapes](./04-interfaces-and-shapes.md) | `implements`, structural object shapes, imported interfaces, and `readonly` |

One storage fact, stated once: `new C()` creates a reference-shaped instance. Two names holding the same instance observe each other's changes — the same aliasing rule as arrays and object literals ([Arrays and object literals](../01-arrays-and-objects.md)).

Next lesson: [Fields and constructors](./01-fields-and-constructors.md).
