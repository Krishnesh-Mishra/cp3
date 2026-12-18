---
title: Generic Functions, Classes, and Interfaces
---
## What this lesson covers

The four homes of a type parameter — **functions**, **classes**, **interfaces**, and **type aliases** — plus the two ways of filling it in: **explicit** arguments you write, and **inference** the compiler does for you.

## The words in plain language

- A **type parameter** is a placeholder kind declared in angle brackets, usually named `T`.
- To **instantiate** is to fill the placeholder with a real kind at a use site.
- **Inference** is the compiler filling the placeholder from the surrounding values.
- A **type argument** is a kind written explicitly in angle brackets at a use site: the `f64` in `identity<f64>(7)`.

## Generic functions

```ts
import console from "std/console";

function identity<T>(value: T): T {
  return value;
}

console.log(`${identity(7)}`); // 7 — inferred: T = f64
console.log(identity("hi")); // hi — inferred: T = string
console.log(`${identity<f64>(7)}`); // 7 — explicit: T = f64, stated by you
```

The placeholder connects the parameter to the result: whatever kind goes in is the kind that comes out, and the checker enforces the connection (`identity<f64>("hi")` is a compile error). Inference applies wherever the arguments determine the kinds reliably; where inference is unavailable, the argument is written explicitly.

## Generic classes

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

const box = new Box<f64>(5);
console.log(`${box.get()}`); // 5
// const wrong = new Box<f64>("hi"); // compile error — argument must be T = f64
// box.value = "text";                  // compile error — field is f64 here
```

The concrete argument becomes part of the instance's static type: a `Box<f64>` and a `Box<string>` are different types, and fields/methods are checked against the filled-in kind.

Omission rules for `new`: a class instantiation that writes **no** type arguments fills missing placeholders from declared defaults (next lesson), or from `undefined` when no default exists — `new Box()` behaves as `new Box<undefined>()` in that case. Writing **more** arguments than declared is an error (`CP3418`).

## Generic interfaces and aliases

```ts
import console from "std/console";

interface PairLike<T> {
  first: T;
  second: T;
}

const pair: PairLike<f64> = { first: 1, second: 2 };
console.log(`${pair.first + pair.second}`); // 3

type Pair<T> = [T, T]; // a two-item tuple of T — an alias, no run-time wrapper
const coords: Pair<f64> = [3, 4];
console.log(`${coords[0]},${coords[1]}`); // 3,4
```

An alias (`type Pair<T> = …`) names a type expression — tuple, array, union, object shape — without creating any run-time object. Generic parameters also appear inside other generics (`Box<Box<f64>>` nests naturally; see the test corpus's `nested_boxes`).

## Generic methods

A class can host a method with its **own** type parameters, independent of the class's:

```ts
import console from "std/console";

class Util {
  identity<T>(x: T): T {
    return x;
  }
}

const u = new Util();
console.log(`${u.identity(5)}`); // 5
console.log(u.identity("hi")); // hi
```

(The `function` keyword spelling — `function identity<T>(…)` inside a class body — is also accepted; both forms appear in the test corpus.)

## One combined example

```ts
import console from "std/console";

function firstOf<T>(items: T[]): T | undefined {
  return items.at(0);
}

class Slot<T> {
  item: T | undefined = undefined;
  put(v: T): undefined {
    this.item = v;
  }
}

console.log(`${firstOf([10, 20])}`); // 10
console.log(firstOf(["a", "b"])); // a
const slot = new Slot<string>();
slot.put("key");
console.log(`${slot.item}`); // key
```

## Limits that matter

- **Generic methods on function-local classes are rejected** (`CP3707`) — a class declared inside a function may not host generic methods.
- There are **no conditional types and no mapped-type syntax**, and no higher-kinded types: a type parameter cannot itself be a generic type constructor. The built-in utility types in the [next-but-one lesson](/language/09-advanced-types/06-utility-types-and-type-queries) cover the common shape-transformations instead.
- An explicit argument that mismatches the inferred/expected kind is a compile error at once (e.g. the corpus's `identity_explicit_arg_mismatch`, `box_wrong_type_error`).

## How it works underneath

Analysis substitutes the type argument for the parameter throughout the declaration's signature and checks the result — for calls, the argument kinds are unified with the parameter positions to solve for the placeholders (that is inference). Nothing generic survives to run time: each instantiation is checked, and then compiled as its concrete self.

## Recap

1. `<T>` declares a placeholder kind; use sites fill it explicitly or by inference.
2. The placeholder *links* positions — input kind `T` guarantees output kind `T` — and the checker enforces the link.
3. Missing arguments at `new` fall back to defaults (next lesson) or `undefined`; excess arguments are `CP3418`.
4. Generic methods add their own parameters; generic methods on function-local classes are `CP3707`.

Next lesson: [Generic Constraints and Defaults](/language/10-generics/02-generic-constraints-and-defaults).
