---
title: "Fields and constructors"
---
## What this lesson covers

How a class stores data: **fields** (one storage slot per instance), **initialisers** (starting values), the **constructor** (the setup routine that runs when `new` creates an instance), optional fields, and the shortcut of **constructor parameter properties**.

## The words in plain language

- A **field** is a named slot that every instance of the class carries. `value: number` on a Counter means *every Counter instance has a `value` box holding a number*.
- An **initialiser** is a starting value written at the declaration: `count: number = 0` means "start each new instance at 0".
- A **constructor** is the special method named `constructor`. It runs exactly once for each instance, at creation, and brings the fields to a valid initial state. A constructor is never called directly; `new` invokes it.
- `this` means "the instance being built / being worked on". Inside the constructor, `this.value = initial` stores the argument into *this new instance's* `value` box.

## A class with fields and a constructor

```ts
import console from "std/console";

class Counter {
  value: number;

  constructor(initial: number) {
    this.value = initial;
  }

  current(): number {
    return this.value;
  }
}

const a = new Counter(10);
const b = new Counter(10);
a.value = 11;
console.log(`${a.current()} ${b.current()}`); // 11 10 — separate instances, separate boxes
```

Each `new` stamps out independent boxes. Changing `a`'s `value` never touches `b`'s — contrast with *aliasing*, where two names hold the *same* instance and do see each other's changes.

## Fields with initialisers

```ts
import console from "std/console";

class Person {
  name: string = "Ada";
  active: boolean = true;
}

const p = new Person(); // no constructor needed: initialisers run instead
console.log(p.name); // Ada
console.log(`${p.active}`); // true
```

A class may have no constructor at all, as long as every field gets a value some other way (initialiser, or assignment in a constructor that does exist).

## The definite-assignment rule

A field declared **without** an initialiser and **never assigned in any constructor** is a compile error (`CP3709`) — every instance would be born with a hole in it. You have three honest fixes:

```ts
class Example {
  a: number = 1; // initialised — fine
  b: number; // assigned in the constructor below — fine
  c!: number; // "definite assignment": you promise a value arrives before use
  d?: number; // optional: may legitimately be absent (next section)

  constructor(b: number) {
    this.b = b;
  }
}
```

The `!` after the name (`c!: number`) is a *promise to the checker*: "this field will hold a real value before anyone reads it, even though the compiler cannot see where". Use it sparingly — it silences a check, so it should only be used when a real assignment path (a setter, a later setup call) exists outside constructors.

## Optional fields

A field declared with `?` is **optional**: it may be absent. It reads as `T | undefined`, assigning `undefined` to it is fine, and reading it without a check is a compile error until you narrow (see [Narrowing](/language/03-control-flow/01-conditions-and-loops/01-conditions/01-if-else-and-narrowing)).

```ts
import console from "std/console";

class Item {
  name: string;
  note?: string;

  constructor(name: string) {
    this.name = name;
  }
}

const it = new Item("x");
if (it.note !== undefined) {
  console.log(it.note.length);
} else {
  console.log("no note"); // no note
}
```

## Constructor parameter properties: fields declared in the parameter list

A constructor parameter carrying an access modifier (`public`, `private`, `protected`) or `readonly` does double duty: it is a parameter **and** it declares an instance field initialised from the argument. This is the standard shortcut for data-holder classes:

```ts
import console from "std/console";

class Point {
  constructor(public x: number, readonly y: number) {}
}

const p = new Point(1, 2);
console.log(`${p.x} ${p.y}`); // 1 2
p.x = 9; // fine — x is a normal public field
console.log(`${p.x}`); // 9
// p.y = 3; // compile error — readonly fields cannot be assigned after construction
```

Rules that the checker enforces:

- The parameter must be a simple name (no destructuring pattern) with a type annotation or a default value.
- It may not duplicate an existing member name.
- `readonly` parameter properties behave like `readonly` fields: set once (here, by the constructor argument), never again from outside.

## One combined example

```ts
import console from "std/console";

class BankAccount {
  balance: number = 0; // initialised
  owner: string; // set by the constructor
  nickname?: string; // optional

  constructor(owner: string, opening: number) {
    this.owner = owner;
    this.balance = opening;
  }
}

const acct = new BankAccount("Ada", 50);
console.log(`${acct.owner} ${acct.balance}`); // Ada 50
console.log(`${acct.nickname}`); // undefined
acct.nickname = "everyday";
console.log(`${acct.nickname}`); // everyday
```

## How it works underneath

- `new C(args)` allocates the instance's field boxes, runs the constructor (with field initialisers applied first, in declaration order), and yields the instance. A class with no declared constructor gets an implicit empty one.
- Fields declared with `?` default to `undefined` — the same "absent" value `pop()` returns on an empty array.
- Parameter properties are sugar verified by the checker: the field and the constructor assignment are both synthesised, subject to the no-duplicate and simple-name rules above.

## Reference cycles

Two instances can reference each other strongly (a parent holding a child that points back), and CP3 reclaims such unreachable cycles automatically — you do not need weak references for ordinary bidirectional links. If a particular shape defeats the compiler's ownership analysis it reports `CP3401` and asks for a supported ownership shape; see [No garbage collector](/internal-engineering/06-optimization-inventory/03-ownership-and-garbage-collection).

## Recap

1. A field is a per-instance slot with a declared type. Initialisers give starting values; otherwise a constructor must assign the field, or the declaration needs `!` or `?`.
2. Optional (`?`) fields read as `T | undefined` and must be checked before use.
3. Parameter properties (`constructor(public x: T)`) declare and initialise fields in one step; `readonly` ones cannot be reassigned afterwards.

Next lesson: [Methods, accessors, and statics](./02-methods-accessors-and-statics.md) — behaviour, computed properties, class-wide members, and privacy.
