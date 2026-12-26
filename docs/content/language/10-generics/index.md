---
title: Generics
---
## What this chapter covers

Imagine a box. You want a box that can hold *anything* — numbers today, names tomorrow — and you want the compiler to check that whatever you put in is what you later take out. Writing a separate `NumberBox`, `StringBox`, and `NailBox` class for every kind of content is wasteful and error-prone.

A **generic** is a declaration with a **type parameter** — a placeholder kind, written `<T>`, that gets filled in with a real kind at each use. `Box<T>` is one recipe with a blank to fill; `Box<f64>` is the recipe stamped for numbers. The compiler checks every filling.

## The words in plain language

- A **type parameter** (`T`) is a placeholder for a kind, declared with angle brackets: `<T>`. By convention `T` stands for "type"; any name works.
- **Instantiating** a generic means filling its placeholders with real kinds: `Box<f64>` instantiates `Box<T>` with `T = f64`.
- **Inference** means the compiler works out the filling from the values you pass, without you writing it.
- A **constraint** (`<T extends Shape>`) limits which kinds may fill a placeholder: only kinds satisfying `Shape`. Violations are caught when the generic is instantiated.
- A **default** (`<T = f64>`) says what fills the placeholder when the use site writes nothing.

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

## The map of this chapter

- [Generic Functions, Classes, and Interfaces](/language/10-generics/01-generic-functions-classes-and-interfaces) — `function identity<T>`, generic classes and interfaces, generic aliases, generic methods, inference vs explicit arguments.
- [Generic Constraints and Defaults](/language/10-generics/02-generic-constraints-and-defaults) — `extends` bounds, `=` defaults, and what the checker rejects.

The built-in utility types (`Partial`, `Pick`, `Record`, `Parameters`, `Awaited`, …) and type-level queries (`keyof`, `T[K]`, type-position `typeof`) are taught in [Unions and type expressions](/language/09-advanced-types/06-utility-types-and-type-queries), where the rest of the type-level toolbox lives.

All of this is resolved during semantic analysis — generics emit no run-time objects of their own. Generic parameters connect a declaration's inputs and outputs so relationships between types are preserved and checked.

## Recap

- A generic is one checked recipe with named blanks; each use fills the blanks, by inference or explicitly.
- Constraints bound the blanks; defaults fill them when a use site writes nothing.

Next lesson: [Generic Functions, Classes, and Interfaces](/language/10-generics/01-generic-functions-classes-and-interfaces).
