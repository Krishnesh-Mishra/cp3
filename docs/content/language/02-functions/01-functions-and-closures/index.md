---
title: Functions and closures
---
## What this lesson covers

A **function** packages steps under a name so the steps are written once and run many times — and so they can work on different inputs each time. This chapter teaches functions from the ground up: declaring and calling them, every way parameters can be shaped, arrow functions as values, **closures** (functions that remember surrounding values), and `async` functions that wait without freezing the program.

## The words in plain language

- A **function** is a named, reusable bundle of steps. `function add(a: f64, b: f64): f64 { return a + b; }` bundles "add these two numbers".
- A **parameter** is an input slot declared in the function header (`a`, `b` above). An **argument** is the actual value supplied at a call (`add(2, 3)` passes `2` for `a` and `3` for `b`).
- A **return type** annotation (`: f64`) promises what kind of value the function hands back. `return x;` stops the function and hands `x` to the caller.
- An **arrow function** is a function written as a value with `=>`: `const double = (n) => n * 2;`. Arrows are how callbacks and closures are most often written.
- A **closure** is a function plus the surrounding values it refers to. In other words, a closure retains the values from the scope where it was written and can read (and, for `let`, update) them later, even after that scope's code has finished running.
- A **higher-order function** is a function that takes another function as a parameter (or returns one). `values.map((v) => v * 2)` is the everyday example.
- **`async`** marks a function whose result arrives later, as a **promise** (a value representing a result still in flight). `await` inside it pauses *that function* until the awaited work settles.

## The map of this chapter

- [Declaring and calling](./01-declaring-and-calling.md) — function declarations, signatures as contracts, hoisting (calling before the definition line), recursion, and the "every path must return" rule.
- [Parameters in depth](./02-parameters.md) — optional parameters (`?`), defaults (`=`), rest parameters (`...`), spread calls, `ref` parameters, destructured parameters, and overloads.
- [Arrow functions and function values](./03-arrow-functions.md) — expression and block bodies, arrows as values (variables, fields, arrays), higher-order functions, and what CP3 deliberately leaves out (function expressions, generators, the `arguments` object).
- [Closures](./04-closures.md) — captured `const` versus `let`, shared versus independent state, loop captures, and closures passed, stored, and returned.
- [Async functions](./05-async-functions.md) — promises, `await`, top-level await, return adoption, and ordering. Promise combinators (`Promise.all`, …) are taught in [Asynchronous programming](../../09-asynchronous-programming/01-promises/04-waiting-for-many-things.md).
- [`this` and method values](./06-this-and-methods.md) — `this` inside class methods, and CP3's rule that a detached method keeps its object (unlike JavaScript).

Generics on functions (`function identity<T>(value: T): T`) are taught in [Generics](/language/05-generics/01-generics); this chapter mentions them only where a signature needs one.

## A first function, complete

```ts
import console from "std/console";

function add(left: f64, right: f64): f64 {
  return left + right;
}

console.log(`${add(2, 3)}`);
```

Expected output:

```text
5
```

Read the header as a contract: two `f64` parameters in, one `f64` out. The checker enforces it at every call — `add("x", 1)` is a type mismatch, `add(1)` is an arity error (`CP3403`), and a body that forgets to return is `CP3504`. The contract exists so callers never have to guess.

## CP3 functions, honestly inventoried

CP3 has exactly three ways to make a callable, and this chapter teaches all three:

1. **Function declarations** — `function name(...) { ... }` at statement level (also usable as class/object methods, in the values chapter).
2. **Arrow functions** — `(...) => ...` as values, assignable to bindings, fields, and arguments.
3. **Methods** — functions declared inside classes (and arrow-valued fields inside object literals).

Deliberately absent, each refused rather than faked: generator functions (`function*` is a parser error — "generators are not supported"), the `arguments` object (`CP3804` banned — use a rest parameter), and JavaScript-style `const f = function () { ... }` expressions (CP3's expression forms are arrows). There is also no test-proven immediately-invoked spelling to teach; name the function, then call it.

## Recap

- A function bundles steps behind a contract: parameter kinds in, result kind out, checked at every call.
- Arrows are functions as values; closures are functions that remember their surroundings.
- `async` functions hand back promises; `await` pauses one function, not the program.

Next lesson: [Declaring and calling](./01-declaring-and-calling.md).
