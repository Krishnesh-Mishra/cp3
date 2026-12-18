---
title: Class Inheritance and Abstract Classes
---
## What this lesson covers

**Inheritance** lets one class build on another: the child (**subclass**) starts with everything the parent (**base class**) has, then adds or replaces pieces. This lesson covers `extends`, **overriding** methods, calling the parent's version with `super`, `instanceof` tests, and **abstract** classes — recipes that deliberately cannot be instantiated until a subclass completes them.

## The words in plain language

- A **base class** (parent) is the class being extended; a **subclass** (child) is the one doing the extending, written `class Dog extends Animal`.
- To **override** a method is to declare, in the subclass, a method with the same name as a base method — the subclass version *replaces* it whenever code calls through the subclass.
- **Dispatch** is the run-time choice of *which* version of a method runs. In CP3, calling `a.greet()` chooses the version belonging to the object `a` actually holds, even if `a` is declared with the base type.
- `super.method()` calls the **base class's** version of a method explicitly, bypassing the override.
- `instanceof` asks: "was this object made by this class (or a subclass of it)?"
- An **abstract** class or method is a deliberate hole in the recipe: it declares behaviour's *shape* but provides no body, and the class cannot be instantiated until a subclass fills every hole.

## `extends` and overriding

```ts
import console from "std/console";

class Animal {
  greet(): string {
    return "base-greet";
  }
}

class Dog extends Animal {
  greet(): string {
    return "dog-greet";
  }
}

const a: Animal = new Dog(); // declared as Animal, actually a Dog
console.log(a.greet()); // dog-greet — dispatch picks Dog's version
const plain = new Animal();
console.log(plain.greet()); // base-greet
```

The override is *checked* against the base member: same name, compatible signature — a mismatched override is a compile error, not a silent surprise. Fields are inherited too: a subclass instance carries the base's field boxes (initialised by the base's initialisers/constructors per the class model) plus its own.

Multiple inheritance is rejected: a class extends **one** base. Interface implementation (many contracts) is the sanctioned way to combine behaviours — see [Interfaces and implements](/language/05-values-and-objects/objects/06-interfaces-and-implements).

## Calling the parent version: `super.method()`

```ts
import console from "std/console";

class Animal {
  speak(): string {
    return "...";
  }
}

class Dog extends Animal {
  speak(): string {
    return super.speak() + " woof";
  }
}

console.log(new Dog().speak()); // ... woof
```

`super.method()` is a *base-qualified* call: it always runs the base implementation, whatever the object's actual class. Use it to extend behaviour ("base behaviour, plus mine") rather than replace it.

## The `override` keyword (optional, validated)

Declaring an overriding member with the `override` modifier is optional — but validated when written: `override` on a member the base class does not declare is a compile error (`CP3305`). Write it when you mean "this replaces a base member" and want the checker to catch renames and typos on either side; leave it off for brand-new members.

## The derived-constructor contract: `super(...)`

Method inheritance is only half the story — constructors have their own contract:

- A derived class whose constructor is declared **with a body** must call `super(...)` (with arguments matching the base constructor) **exactly once**, as its construction step (`CP3404` otherwise). `super(...)` anywhere else — base-class constructors, methods, plain functions — is refused.
- A subclass that declares **no constructor of its own** inherits the base constructor and forwards to it: `new Dog(...)` passes its arguments straight to the base recipe.

## Asking what an object really is: `instanceof`

```ts
import console from "std/console";

class Animal {
  greet(): string {
    return "hello";
  }
}

class Dog extends Animal {}

const pet: Animal = new Dog();
console.log(`${pet instanceof Dog}`); // true
console.log(`${pet instanceof Animal}`); // true — a Dog is an Animal
console.log(`${new Animal() instanceof Dog}`); // false
```

`instanceof` does **not** narrow: inside the true branch of `if (pet instanceof Dog)`, `pet` keeps its declared type, so Dog-only members remain compile errors (the checker reports the unknown member). To use subclass members safely, declare the variable as the subclass — or narrow a union with a supported guard (see [Type Narrowing](/language/09-advanced-types/02-type-narrowing)).

## Abstract classes and abstract methods

```ts
import console from "std/console";

abstract class Shape {
  abstract area(): f64;

  name(): string {
    return "shape";
  }
}

class Circle extends Shape {
  area(): f64 {
    return 3;
  }
}

const c = new Circle();
console.log(`${c.area()} ${c.name()}`); // 3 shape — own area(), inherited name()
// const s = new Shape(); // compile error (CP3413): abstract classes cannot be instantiated
// class Square extends Shape {} // compile error (CP3701): missing area()
```

Rules:

- `abstract class` cannot be instantiated (`new Shape()` is `CP3413`).
- An `abstract` method declares a signature with **no body**. A concrete (instantiable) subclass must implement every abstract member it inherits; forgetting one is `CP3701`, and the diagnostic lists what is missing.
- Concrete methods on an abstract class are inherited normally — `name()` above works on every subclass.

## One combined example

```ts
import console from "std/console";

abstract class Worker {
  abstract describe(): string;
  greet(): string {
    return `hi, I am a ${this.describe()}`;
  }
}

class Bee extends Worker {
  describe(): string {
    return "bee";
  }
}

const w: Worker = new Bee();
console.log(w.greet()); // subclass supplies describe(); greet() is inherited: hi, I am a bee
console.log(`${w instanceof Bee}`); // true
```

Note the *template method* pattern hiding there: the base class's `greet()` calls `this.describe()`, which dispatches to the subclass implementation. That single pattern is the backbone of most class-hierarchy designs.

## How it works underneath

- Dispatch is determined by the object's actual class, not the static type of the variable holding it — that is what "virtual dispatch" means. A method overridden anywhere in the program participates, including calls through base-typed and interface-typed handles.
- Private (`#name`/`private`) members are excluded from dispatch: they belong to the declaring class alone, so a subclass member of the same name is a different member, not an override.
- A method that returns `this` (fluent style: `add(x) { …; return this; }`) is fully supported, including across module boundaries.

## Common pitfalls

1. Declaring the variable as the base type does **not** freeze behaviour to the base version — the object's real class wins the dispatch.
2. `super.method()` is the only way to reach the overridden base version; there is no "call the parent through the instance".
3. An abstract class is a hole-filling contract: the subclass *must* implement every abstract member, or it too is abstract (and still cannot be instantiated until completed).
4. One base class only. For multiple behaviours, implement multiple interfaces.

## Inheritance across modules

An exported class imported in another file is **nominal**, not merely structural: `new Imported()`, `instanceof`, `extends`, and `implements` all work in the importing file, including for generic classes — the importer's compiler re-registers the declaration. (Cross-module behaviour generally is covered in [Modules](/language/12-modules-and-imports/01-importing-and-exporting-modules).)

## Recap

1. `class Child extends Parent` inherits fields and methods; redeclaring a method overrides it, checked against the base signature.
2. Dispatch follows the object's actual class. `super.m()` reaches the base version on purpose.
3. `instanceof` tests the real class — but does not narrow the type inside the branch.
4. `abstract` classes/methods declare holes: no instantiation of the abstract class (`CP3413`), and concrete subclasses must fill them (`CP3701`).

Next lesson: [Interfaces and implements](/language/05-values-and-objects/objects/06-interfaces-and-implements) — promises a class or object can make, and how the checker enforces them.
