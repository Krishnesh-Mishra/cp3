---
title: Arrow Functions
---
## What this lesson covers

An **arrow function** is a function written as a value: `(params) => body`. Because it is a value, it can be stored in a variable, placed in an object field, held in a list, passed as an argument, and returned — the foundation of callbacks and closures. This lesson teaches both arrow body shapes, single-parameter shorthand, contextual typing (when annotations may be omitted), and higher-order functions. The remembering behaviour arrows exhibit is the next lesson ([Closures](/language/10-functions-and-closures/05-closures)).

## The words in plain language

- An **expression body** is the short form: `=> value`. The function's result is that value, computed once. No `return` keyword appears.
- A **block body** is the long form: `=> { statements }`. It is an ordinary statement block; without an explicit `return`, the result is `undefined`.
- A **function value** is any callable treated as data: assigned, stored, passed, returned. Arrow functions and declared functions alike can be function values.
- A **higher-order function** takes a function as a parameter (or returns one). Array methods such as `map`/`filter`/`reduce` are the everyday examples: the per-element function is supplied by the caller, and the method drives the loop.
- **Contextual typing** means the expected function type at a use site guides how an arrow's parameters are read. In `apply((n) => n + 1, 5)` where `apply` expects `(n: f64) => f64`, the checker already knows `n` is a `f64` — the arrow needs no annotation.

## The core pattern, combined

```ts
import console from "std/console";

let add = (a: f64, b: f64): f64 => a + b;
let double = (n: f64): f64 => n * 2;
let addBlock = (a: f64, b: f64): f64 => { return a + b; };
let log = (s: string): undefined => { console.log(s); };

console.log(`${add(1, 2)} ${double(4)} ${addBlock(3, 4)}`);
log("hey");
```

Expected output:

```text
3 8 7
hey
```

1. Expression bodies (`=> a + b`) return their expression's value automatically.
2. Block bodies (`=> { return a + b; }`) behave exactly like a named function's body, including needing `return` for a value.
3. `log` shows the effect-only shape: block body, result kind `undefined`, no return needed.
4. A single unparenthesised parameter is also accepted — including annotated: `x: f64 => x * 2` parses. The parenthesis-free form is the everyday spelling for callbacks like `x => x > 1`; `(n: f64) => n * 2` works too.

## Arrows as values: stored, passed, returned

```ts
import console from "std/console";

function twice(f: (a: f64, b: f64) => f64): f64 {
  return f(2, 3) * 2;
}

function add(a: f64, b: f64): f64 {
  return a + b;
}

let obj = { double: (n: f64): f64 => n * 2 };

console.log(`${twice(add)}`);
console.log(`${obj.double(5)}`);
```

Expected output:

```text
10
10
```

- Passing the *declared* function `add` as an argument works exactly like passing an arrow: both are function values of type `(a: f64, b: f64) => f64`.
- An arrow stored in an object field is called through the field like any method-shaped value (`obj.double(5)`).
- Returning arrows is how closures are manufactured — the next lesson builds counters and adders this way.

## Higher-order functions, honestly

```ts
import console from "std/console";

function apply(f: (n: f64) => f64, x: f64): f64 {
  return f(x);
}

console.log(`${apply((n) => n + 1, 5)}`);
```

Expected output:

```text
6
```

The arrow `(n) => n + 1` carries no annotations at all: the parameter `f` is declared with the function type `(n: f64) => f64`, so contextual typing supplies `n: f64` and the result `f64`. If the arrow is annotated anyway (`(n: f64): f64 => n + 1`), the annotation must *agree* with the expected type — a mismatched annotation is a type error, not a silent override. This is the pattern behind every array callback in the language: `values.map((value) => value * 2)` reads `value` at the array's element kind.

## Declared function or arrow — choosing

| Need | Reach for |
| --- | --- |
| A named, reusable operation with a documented contract | A function declaration (hoisted, and named wherever the operation is discussed) |
| A short callback inline at the call site | An arrow |
| A closure that remembers surrounding values and is stored/returned | An arrow (or a declaration — both capture; see [Closures](/language/10-functions-and-closures/05-closures)) |
| Recursion by name | A declaration, or a named arrow binding used through the binding |
| A method on a class | A class method declaration (see [this and Object Methods](/language/10-functions-and-closures/06-this-and-methods)) |

Semantically the two callable forms compute identically; the choice is about naming, hoisting, and where the value lives. (Arrow bindings obey normal binding rules: a `const` arrow cannot be reassigned, a `let` arrow can — and its optional/rest parameter shape is preserved for arity checking at calls through the binding.)

## What CP3 deliberately leaves out

Three JavaScript/TypeScript habits have no CP3 form, each refused instead of faked:

- **Function expressions** (`const f = function (n) { ... }`): there is no such expression form. Write an arrow (`const f = (n) => ...`) or a declaration.
- **Generators** (`function* gen() { yield 1; }`): the parser rejects the `*` with "generators are not supported". There is no `yield` in CP3.
- **The `arguments` object**: banned (`CP3804`). Rest parameters (`...nums`) are the replacement (see [Parameters](/language/10-functions-and-closures/02-function-parameters)).

## Generic arrows

An arrow may carry its own type parameters, written before the parameter list: `<T>(x: T) => x`. Type arguments are inferred at the call site (or written explicitly: `identity<f64>(42)` for a declared generic). The full story, including constraints, is the [Generics chapter](/language/13-generics); arrows differ from declarations here only in spelling.

## Common pitfalls

- **Expecting an expression body to need `return`.** It returns implicitly — that is its point. Conversely, a block body without `return` yields `undefined`, however value-like its last statement looks.
- **Annotating a callback against its context.** If the expected function type disagrees with the annotation, the annotation is rejected. Fix the annotation or the expected type.
- **Writing `const f = function () {...}` from JavaScript habit.** Use an arrow.
- **Reassigning through a `const` arrow binding.** The binding rule applies to function values exactly as to numbers.

## Recap

- `=> expression` returns the expression; `=> { ... }` is a block needing explicit `return` for a value.
- Arrows are values: store them, pass them (contextually typed), return them.
- Declared functions and arrows compute the same; declarations hoist and bear names, arrows live inline.
- No function expressions, no generators, no `arguments` — arrows, declarations, and rest parameters cover the territory.

Next lesson: [Closures](/language/10-functions-and-closures/05-closures) — functions that remember.
