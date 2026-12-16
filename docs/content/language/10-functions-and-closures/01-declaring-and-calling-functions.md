---
title: Declaring and Calling Functions
---
## What this lesson covers

The foundational pattern of the language: declare a function with a checked signature, call it with arguments, receive its result. This lesson teaches declaration syntax, return-kind annotations (including the `undefined` spelling for "no useful result"), declaration hoisting, recursion, and the rule that a value-returning function must return on *every* path.

## The words in plain language

- A **signature** is the header contract: parameter names and kinds, then the result kind. `function add(a: f64, b: f64): f64` has signature "two numbers in, a number out".
- **Calling** a function runs its body with the arguments bound to the parameters, then continues where the call was made.
- `return value;` stops the function immediately and hands `value` to the caller. A bare `return;` stops it handing back nothing.
- **Recursion** is a function calling itself (directly or through a partner) to solve smaller versions of the same problem, until a base case stops the descent.
- **Hoisting** for function declarations means the *whole declaration* — name, signature, and body — is available before its line within the block. A call written above the declaration works. (Contrast `var`, where only the name hoists; see [The var Keyword and Hoisting](/language/02-variables-and-constants/03-the-var-keyword-and-hoisting).)

## The core pattern, combined

```ts
import console from "std/console";

function add(left: f64, right: f64): f64 {
  return left + right;
}

function report(message: string): undefined {
  console.log(message);
}

console.log(`${add(2, 3)}`);
report("done");
```

Expected output:

```text
5
done
```

1. `add` declares two `f64` parameters and a `f64` result. Every `return` path must produce a `f64`.
2. `report` declares `undefined` as its result kind: "this function exists for its effect (printing) and hands back nothing useful". Inside it, a bare `return;` would also be legal. This is the CP3 spelling — `void` is rejected (`CP3420`; see [Retired type names](/language/03-data-types/04-rejected-type-names)).
3. Calls are checked against the signature: wrong argument *count* is `CP3403`, wrong argument *kind* is a type mismatch (`CP3401` family), calling a name that is not a function at all is refused as well.

## Calling before the definition line

```ts
import console from "std/console";

console.log(`${answer()}`);

function answer(): f64 {
  return 42;
}
```

Expected output:

```text
42
```

Function declarations are hoisted within their block: the checker registers every declaration's signature before checking the block's statements, so order between a call and its declaration does not matter. Two mutually-calling functions (`isEven`/`isOdd`) work the same way. Do not rely on this to write tangled code — top-down reading order is kinder — but do recognise it when legacy code calls helpers defined below.

## Recursion, the honest shape

```ts
import console from "std/console";

function fact(n: f64): f64 {
  if (n <= 1) {
    return 1;
  }
  return n * fact(n - 1);
}

console.log(`${fact(5)}`);
```

Expected output:

```text
120
```

The pattern to copy: a **base case** that returns without recursing (`n <= 1`), and a **recursive step** that calls the function on a smaller input (`fact(n - 1)`) and returns the combined result. Every call path must still return a `f64` — the subject of the next section.

## Every path must answer (CP3504)

A function annotated with a non-`undefined` result must return a value on *every* execution path. Falling off the end is a compile error (`CP3504`, "may fall off the end"):

```ts
// function f(x: f64): f64 {
//   if (x > 0) {
//     return 1;
//   }
// }  // error: the x <= 0 path returns nothing
```

The checker analyses branches: an `if`/`else` where both arms return is complete; an `if` without `else` is not; a `switch` needs a `default` arm that returns (or an equivalent covering structure) — the control-flow chapter teaches the branch analysis in full. The fix is always one of:

1. Add the missing `return` (possibly after the `if`, covering the fall-through path), or
2. Change the result kind to `undefined` if "nothing" was the honest answer all along.

Note the asymmetry: an `undefined`-result function needs no return at all — reaching the end *is* its answer.

## Unannotated parameters

CP3 accepts a parameter with no annotation (`function asNumber(x): f64 { return x; }` compiles and `asNumber(5)` prints `5` in the test suite). Understand what that means before using it: the parameter receives a permissive internal kind, so the checker cannot verify what callers pass or what operations are safe on it. The result annotation (`: f64`) still checks the `return`. This is a compatibility convenience, not a style: annotate parameters at every real boundary, or accept that `asNumber("text")` will not be stopped by the kind system. (The same permissiveness is how rest parameters and some callbacks are written in older code — see [Parameters](/language/10-functions-and-closures/02-function-parameters).)

## Overloads, generics, and locked names

- **Overloads**: declaring the same function name twice with *different* signatures creates an overload set resolved per call by arity and kinds — taught as the last section of [Parameters](/language/10-functions-and-closures/02-function-parameters). An *identical* second signature is a duplicate-declaration error, not an overload.
- **Generic functions** (`function identity<T>(value: T): T`) preserve input kinds through the signature; see [Generics](/language/13-generics).
- **Function-name bindings are locked**: a function declaration's name cannot be reassigned (it is declared as a constant-like binding). `fact = somethingElse;` is refused.

## Common pitfalls

- **Forgetting a return path.** Returning on the tested path is not returning on every path. Let the `CP3504` message identify the uncovered arm, then close it.
- **Annotating `: void` out of TypeScript habit.** Rejected (`CP3420`); write `: undefined`.
- **Calling with the wrong count.** Missing and extra arguments are both `CP3403` errors — unless the parameters are optional, defaulted, or rest (next lesson).
- **Assuming arrow bindings hoist like declarations.** A `const` arrow exists only from its line (see [Arrow functions](/language/10-functions-and-closures/04-arrow-functions)).

## Recap

- `function name(params): Result { ... }` — the header is a checked contract.
- No-result functions are annotated `undefined`; bare `return;` is legal there.
- Declarations hoist within their block; value-returning functions must return on every path (`CP3504` otherwise).
- Annotate parameters; unannotated ones are permissive, not smart.

Next lesson: [Function Parameters and Arguments](/language/10-functions-and-closures/02-function-parameters).
