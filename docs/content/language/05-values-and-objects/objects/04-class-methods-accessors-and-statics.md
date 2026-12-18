---
title: Class Methods, Accessors, and Statics
---
## What this lesson covers

Behaviour: **methods** (functions inside the class, run against an instance), **accessors** (`get`/`set` — computed properties that read and write like fields), **`static`** members (belonging to the class itself, not to each instance), **static blocks** (one-time class setup), and **privacy** — keeping members for the class's own use.

## The words in plain language

- A **method** is a function declared inside a class body. When you call `counter.increment()`, the method runs with `this` bound to `counter`.
- A **property** is any named thing you can read or write with dot syntax: `counter.value`. Fields are stored properties; *accessors* are computed ones.
- An **accessor** is a pair: a **getter** (`get`) that runs when the property is *read*, and a **setter** (`set`) that runs when it is *written*.
- A **static member** belongs to the class (the cookie cutter), not to each cookie. There is exactly one of it, shared by all instances, and you reach it through the class name: `Registry.all`.
- A **static block** is a `static { … }` chunk of statements run once, when the class is set up.
- **Private** means "only this class's own code may touch it".

## Methods and `this`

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

  reset(): undefined {
    this.value = 0;
  }
}

const c = new Counter(0);
console.log(`${c.increment()}`); // 1
c.reset();
console.log(`${c.value}`); // 0
```

Notes:

- Parameters, return types, and bodies are checked like ordinary functions. A method with no annotated return type infers it.
- Methods may also be spelled with the `function` keyword in a class body (`area(): f64 { … }` and `function area(): f64 { … }` are both accepted forms in the corpus). The short spelling above is the house style of this chapter.
- **Extracting a method keeps `this` in CP3.** `const f = c.increment; f()` still runs with `c` as its receiver — CP3 binds an extracted method value to its instance, unlike JavaScript. (Arrow-valued fields are plain function values and get no such binding; see [this and Object Methods](/language/08-functions-and-closures/06-this-and-methods).)

## Accessors: `get` and `set`

An accessor makes a property *computed*: reading `temp.celsius` runs the getter; writing `temp.celsius = 21` runs the setter, which receives the assigned value as its single parameter. There is no automatic backing field. Where storage is required, a real field is declared and used inside the pair (the standard pattern below).

```ts
import console from "std/console";

class Temperature {
  private raw: f64 = 0;

  get celsius(): f64 {
    return this.raw;
  }

  set celsius(value: f64) {
    this.raw = value;
  }
}

const t = new Temperature();
t.celsius = 21;
console.log(`${t.celsius}`); // 21 — the setter stored it; the getter returned it
```

The getter without an annotation infers its return type from its body (`get value() { return this.amount; }` reads as `f64`). Accessors can be `static` too, and either half of the pair can be declared alone (a read-only computed property needs only `get`).

## Static members and static blocks

```ts
import console from "std/console";
import { Map } from "std/collections";

class Registry {
  static all: Map<string, f64>;

  static {
    Registry.all = new Map<string, f64>();
  }

  static register(name: string, value: f64): undefined {
    Registry.all.set(name, value);
  }
}

Registry.register("ada", 9);
console.log(`${Registry.all.get("ada")}`); // 9 — one shared map for the whole class
```

- A static field is declared **without** being per-instance; referencing it through an instance is an error — use the class name.
- A `static { … }` block runs its statements **once**, when the class is first set up. Inside it, `this` is *not* available; reach static members through the class name, as above. (A static block is checked in the enclosing class scope.)
- One or more static blocks may appear in a class body.

## Privacy: `private` and `#name`

Two spellings, one rule-set:

```ts
import console from "std/console";

class Vault {
  private code: f64 = 41; // the modifier spelling
  #token: string = "abc"; // the #-name spelling

  tryCode(guess: f64): bool {
    return guess === this.code;
  }

  tokenPrefix(): string {
    return this.#token;
  }
}

const v = new Vault();
console.log(`${v.tryCode(41)}`); // true
console.log(v.tokenPrefix()); // abc
// v.code        // compile error — private, outside the class
// v.#token      // compile error — private, outside the class
```

Both forms work for fields, methods, and accessors, and both combine with `static`. Private members are excluded from virtual dispatch: a subclass cannot override a `#name`/private member it cannot see. `protected` marks the middle tier (class and subclasses) and is checked the same way. Prefer marking private the things that are implementation details — internals you may change freely — and keep the public surface small and stable.

## One combined example

```ts
import console from "std/console";

class Thermostat {
  private stored: f64 = 20;

  get mode(): string {
    return this.stored >= 22 ? "warm" : "cool";
  }

  set setting(v: f64) {
    this.stored = v >= 10 && v <= 30 ? v : this.stored;
  }

  static unit: string = "C";
}

const home = new Thermostat();
home.setting = 25;
console.log(home.mode); // warm
home.setting = 99; // rejected by the setter's guard: stays 25
console.log(home.mode); // warm
console.log(Thermostat.unit); // C
```

## How it works underneath

- A method call through an instance dispatches on the instance's actual class (see [Inheritance](/language/05-values-and-objects/objects/05-class-inheritance-and-abstract-classes)); a static call through the class name does not involve any instance.
- Accessor reads/writes are ordinary member accesses that the compiler rewires to the getter/setter bodies; `this` inside those bodies is the instance (or the class, for static accessors).
- Static initialisers and static blocks run once during class setup, before any instance exists — which is why `Registry.all` must be created there rather than in a constructor.

## Recap

1. Methods run with `this` = the instance; extracting a method value keeps that receiver (the extracted function stays bound to its instance).
2. `get`/`set` pairs make computed properties; storage, if wanted, is a real (usually private) field used inside the pair.
3. `static` members belong to the class, are reached by class name, and initialise once — via initialisers or `static { … }` blocks.
4. `private` and `#name` are equivalent privacy spellings, for instance and static members alike; private members do not participate in overriding.

Next lesson: [Class Inheritance and Abstract Classes](/language/05-values-and-objects/objects/05-class-inheritance-and-abstract-classes).
