---
title: "Code that works for any kind (generics)"
---
## What generics are, in plain words

Imagine a box. You want a box that can hold *anything* — numbers today, names tomorrow — and you want the compiler to check that whatever you put in is what you later take out. Writing a separate `NumberBox`, `StringBox`, and `NailBox` class for every kind of content is wasteful and error-prone.

A **generic** is a declaration with a **type parameter** — a placeholder kind, written `<T>`, that gets filled in with a real kind at each use. `Box<T>` is one recipe with a blank to fill; `Box<f64>` is the recipe stamped for numbers. The compiler checks every filling.

```ts
import console from "std/console";

class Box<T> {
  value: T;

  constructor(value: T) {
    this.value = value;
  }

  get(): T {
    return this.value;
  }
}

const numbers = new Box<f64>(5);
const words = new Box<string>("hi");
console.log(`${numbers.get()}`); // 5
console.log(words.get()); // hi
```

## The words in plain language

- A **type parameter** (`T`) is a placeholder for a kind, declared with angle brackets: `<T>`. By convention `T` stands for "type"; any name works.
- **Instantiating** a generic means filling its placeholders with real kinds: `Box<f64>` instantiates `Box<T>` with `T = f64`.
- **Inference** means the compiler works out the filling from the values you pass, without you writing it.
- A **constraint** (`<T extends Shape>`) limits which kinds may fill a placeholder: only kinds satisfying `Shape`.
- A **default** (`<T = f64>`) says what fills the placeholder when the use site writes nothing.

## The map of this chapter

| Lesson | What it teaches |
| --- | --- |
| [Generic functions, classes, and interfaces](./01-generic-functions-classes-and-interfaces.md) | `function identity<T>`, generic classes and interfaces, aliases, generic methods, inference vs explicit arguments |
| [Constraints and defaults](./02-constraints-and-defaults.md) | `extends` bounds, `=` defaults, and what the checker rejects |
| [Utility types and type-level queries](./03-utility-types-and-type-queries.md) | The eleven built-in utilities (`Partial`, `Pick`, `Record`, `Parameters`, `Awaited`, …), `keyof`, `T[K]`, type-position `typeof`, and `as const` |

All of this is resolved during semantic analysis — generics and the type-level features emit no run-time objects of their own. Generic parameters connect a declaration's inputs and outputs so relationships between types are preserved and checked.

Next lesson: [Generic functions, classes, and interfaces](./01-generic-functions-classes-and-interfaces.md).
