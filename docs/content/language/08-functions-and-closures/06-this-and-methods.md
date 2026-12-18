---
title: this and Object Methods
---
## What this lesson covers

Inside a class, methods need a way to talk about *the object they were called on*. That way is **`this`**. This lesson teaches where `this` exists, what kind it has, and CP3's one deliberate difference from JavaScript: a method pulled off its object **keeps** its object — detaching a method does not lose `this`.

## The words in plain language

- **`this`** is a hidden parameter the language supplies inside class methods, constructors, and accessors (getters/setters). It refers to the instance the method was invoked on — the object before the dot at the call site.
- A **method value** results from reading a method without calling it: `const f = counter.read;`. In JavaScript that detaches the function from its object and `this` is lost. In CP3 it is not — see below.
- Methods declared in a class, and arrow functions stored in fields, are both callable member values (the objects chapter teaches class syntax; this page is about the `this` contract only).

## The core pattern

```ts
import console from "std/console";

class Counter {
  n: f64 = 10;
  read(): f64 {
    return this.n;
  }
  bump(): f64 {
    this.n = this.n + 1;
    return this.n;
  }
}

const c = new Counter();
console.log(`${c.read()} ${c.bump()} ${c.read()}`);
```

Expected output:

```text
10 11 11
```

`this.n` reads (and here writes) the field of the instance the method ran on. `this` is typed as the enclosing class: inside `Counter`, `this` is a `Counter`, so `this.n` is checked as its declared `f64` field, and a typo like `this.m` is a compile error, not a silent `undefined`. Calling another method through `this` (`this.reset()`) dispatches on the actual instance, subclasses included — inheritance itself is taught in [Classes and interfaces](/language/05-values-and-objects/objects).

## The CP3 difference: detached methods keep their object

```ts
import console from "std/console";

class Counter {
  n: f64 = 10;
  read(): f64 { return this.n; }
}

const c = new Counter();
const f = c.read;
console.log(`${f()}`);
console.log(`${f()}`);
```

Expected output:

```text
10
10
```

Reading `c.read` produces a bound method value: the object travels with it, so calling `f()` later — detached from any dot — still reads `c.n` and prints `10`, every time. (Two separate compiler-suite tests pin exactly this, including the `let f = c.getX;` spelling.)

JavaScript detaches methods from their receivers; CP3 does not. No `.bind(...)`-style rescue is needed for a detached method, because there is no unbound-detach failure mode. The practical consequence is direct: passing `obj.method` as a callback is safe, and the receiver is the object from which the method was taken.

## Where `this` exists — and where it does not

`this` is supplied by the language in these class-member contexts, and the checker declares it there with the enclosing class as its kind:

1. **Methods** (`read() { return this.n; }`)
2. **Constructors** (`constructor(...) { this.n = ...; }`)
3. **Accessors** (getters/setters — see [Class Methods, Accessors, and Statics](/language/05-values-and-objects/objects/04-class-methods-accessors-and-statics))
4. **Field initialisers** (`x: f64 = this.computeDefault();` runs with the instance as `this`)

A free-standing function or arrow written outside a class has no supplied `this` of its own. (An arrow written *inside* a method refers to names from the method's scope, like any capture — but write class code so that `this` use stays in methods, constructors, and accessors where the contract is explicit, and do not build designs that depend on `this` leaking through nested plain functions. The class chapter owns these shapes in full.)

## Related lessons

- **Private fields** (`#value`, `private` members) are still reached through `this` and enforced by the checker — see the classes lessons in [Classes and interfaces](/language/05-values-and-objects/objects).
- **Narrowing through `this`**: guarded member checks such as `if (this.n === undefined) { return 0; } return this.n + 1;` narrow the field for the following lines — the [narrowing lesson](/language/09-advanced-types/02-type-narrowing) lists member/`this` chains among the supported guards.
- **`super`** calls and inherited constructors live in the classes chapter; from this page's seat, note only that `this` always denotes the actual instance, even when the executing method was declared on a base class.

## Common pitfalls

- **Importing the JavaScript detached-method fear.** CP3 methods carry their receiver; `const f = c.read; f()` works, by test.
- **Using a bare field name inside a method** (`return n;` meaning the field). Fields are reached through `this.n`; the bare name is a (missing) local.
- **Expecting `this` in a top-level function.** It is supplied only in methods, constructors, and accessors.
- **Assuming detaching copies the object.** The bound method references the *same* instance — later field writes are visible through it, exactly as through the original name.

## Recap

- `this` = the instance a method/constructor/accessor is running on, typed as the enclosing class.
- Detached CP3 method values keep their receiver — passing `obj.method` as a callback is safe.
- Fields are always reached as `this.field` inside class members.

End of the functions chapter. Next in the course are [Native types](/language/04-numbers), for exact numeric widths, and [Global builtins](/language/15-global-built-ins), for the ambient names.
