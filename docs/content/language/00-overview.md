---
title: Language overview
---
## What this lesson covers

This page maps the whole **Language** section: the subject of each chapter, the order in which the chapters are taken, and the reason for that order. No code is required to follow this page -- it is the orientation lesson that precedes the lessons proper.

Think of the Language section as a staircase you climb one step at a time. Each step builds on the one below it:

1. **Giving values names** -- how to create a name, what kind of value it may hold, where the name can be seen, and how to unpack several values into several names.
2. **Functions and closures** -- how to package steps into reusable pieces, remember values between calls, and wait for slow work without freezing.
3. **Choosing and repeating work** -- how programs make decisions (`if`, `switch`) and repeat work (`for`, `while`, `for...of`).
4. **Lists, text, objects and classes** -- the everyday containers: numbered lists, text, labelled objects, classes with behaviour, and enums.
5. **Code that works for any kind (generics)** -- writing a recipe once and letting the caller choose the kind, while staying fully checked.
6. **Splitting code into files, and handling mistakes** -- sharing code between files with modules, and failing safely with errors.
7. **Asynchronous programming** -- waiting without freezing: promises in depth, timers and the event loop, everyday awaited patterns, cancelling work, and parallel threads.

After the staircase come the side chapters you open when a need arises: precise numbers, raw bytes, and the tools that are always there without an import.

## The words in plain language

Three words appear on almost every page of this course. Learn them here, once:

- **Binding** -- a *name tied to a value*. The declaration `let count = 5` creates a binding called `count` that points at the value `5`. In other words, a binding is a labelled box: the label is the name, and the contents are the value.
- **Type** -- the *kind* of value inside a box, and therefore the operations permitted on it. An `i32` value may be added to another compatible integer; a `string` may not. The compiler checks types **before** a program runs, so a mistake such as adding text to a number is caught during writing, not by a user.
- **Scope** -- *where a name can be seen*. A name declared inside a small block of code can often only be used inside that block. In other words: scope is the room where the labelled box sits. Outside the room, the label means nothing.

## The reading order

Read the chapters in this order. Each lesson assumes only the lessons before it.

### Step 1 -- Giving values names

- [Giving values names](./01-variables-and-bindings/index.md) -- the chapter overview: names, kinds, and the words used for both.
- [Creating names with let and const](./01-variables-and-bindings/01-bindings/index.md) -- creating names with `let`, `const`, and the older `var`; changing a name's value. (The `var` lesson is there mainly for readers coming from JavaScript; new CP3 code uses `let`/`const`.)
- [Kinds of values (types)](./01-variables-and-bindings/02-types/index.md) -- the everyday kinds of values, when the kind must be written explicitly and when the compiler infers it, and how to fix the errors that occur. The formal list/object spellings at the end of this chapter are revisited with Step 4, where you use those values for real.
- [Mutability](./01-variables-and-bindings/03-mutability.md) -- the difference between *replacing the value in a box* and *changing the thing the box points at*. This is the most misunderstood idea in the language, so it gets its own lesson.
- [Scope and initialization](./01-variables-and-bindings/04-scope-and-initialization.md) -- where names live, when they receive their first value, and what happens when a name is read too early.
- [Destructuring](./01-variables-and-bindings/05-destructuring.md) -- unpacking a list or an object into several names in one line.

### Step 2 -- Functions

- [Functions and closures](./02-functions/01-functions-and-closures/index.md) -- named functions, arrow functions, parameters with defaults, functions that remember values between calls (**closures**, defined there in plain words), and introductory `async` functions.

### Step 3 -- Choosing and repeating

- [Choosing and repeating work](./03-control-flow/01-conditions-and-loops/index.md) -- decisions first ([Making decisions](./03-control-flow/01-conditions-and-loops/01-conditions/index.md): `if`/`else`, `switch`, boolean operators), then repetition ([Repeating work: loops](./03-control-flow/01-conditions-and-loops/02-loops/index.md): counted `for`, `while`, `for...of`, `for...in`, and leaving loops early).

### Step 4 -- Lists, text, objects and classes

- [Lists, text, objects and classes](./04-values-and-objects/index.md) -- the chapter overview. Everyday containers first: object literals, then [Lists (arrays)](./04-values-and-objects/04-arrays/index.md) and [Text (strings)](./04-values-and-objects/05-strings/index.md); then [Classes: objects with behaviour](./04-values-and-objects/02-classes-and-interfaces/index.md) (fields, constructors, methods, inheritance, interfaces) and [Enums](./04-values-and-objects/03-enums.md).

### Steps 5 and 6 -- Reuse and organisation

- [Code that works for any kind (generics)](./05-generics/01-generics/index.md) -- code that works with any type while staying fully checked.
- [Splitting code into files, and handling mistakes](./06-modules-and-errors/index.md) -- sharing code across files ([Modules](./06-modules-and-errors/01-modules.md)) and failing on purpose, catching failures, and cleaning up ([Errors](./06-modules-and-errors/02-errors.md)).

### Step 7 -- Asynchronous programming

You met `async` functions back in Step 2; this chapter teaches the whole subject properly. [Promises: a result that arrives later](./09-asynchronous-programming/01-promises/index.md) goes deep on promises, `await`, `.then`/`.catch`/`.finally`, and waiting for many things at once. [Waiting with timers and the event loop](./09-asynchronous-programming/02-timers/index.md) teaches `setTimeout`, `sleep`, `setInterval`, microtasks, and immediates. [Everyday async patterns](./09-asynchronous-programming/03-patterns/index.md) covers one-at-a-time vs all-at-once, building timeouts, and cancelling with abort signals. Finally, [Parallel work: threads, not just waiting](./09-asynchronous-programming/04-parallel/index.md) teaches `parallel.for`/`reduce`/`run` and the `Worker`/`Thread` names -- real threads for CPU work, distinct from async waiting on one event loop.

### The side chapters

- [Numbers, precisely (native types)](./07-native-types/index.md) -- fixed-width integer kinds (`i8` to `u128`), `f32`, and checked arithmetic. Open this when exactness or width matters; the friendly everyday number (`f64`, bare literals as `i32`) is enough until then.
- [Working with bytes: Buffer, Blob and File](./08-buffer/index.md) -- raw bytes as built-in tools, with no import needed. Open this when files, network messages, or other binary data arrive; text (`string`) is for people, a `Buffer` is for exact bytes.
- [Tools that are always there (built-ins)](./99-global-builtins/index.md) -- the names that are always available with no import: `Object`, `Promise`, `setTimeout`, `parseTo`, `parallel`, and many more. Think of this chapter as the index of the built-in toolbox.

## One rule to carry through the whole course

CP3 syntax deliberately resembles TypeScript, and much of it is shared: readers who know TypeScript will find the lessons familiar. Three popular TypeScript spellings are nevertheless **deliberately rejected**, because CP3 refuses to present a value as checked when it is not:

- `any` -- rejected (`CP3806`). There is no "anything goes" type.
- `void` -- rejected as an annotation (`CP3420`). Write `undefined` for "produces no value".
- `unknown` -- rejected as an annotation (`CP3421`). Write a concrete type, or `object` for an untyped value.

The [retired type names page](./01-variables-and-bindings/02-types/04-retired-type-names.md) explains the replacement spellings, and the [resolving type errors page](./01-variables-and-bindings/02-types/05-resolving-type-errors.md) teaches how to read every diagnostic the checker can produce in this area.

## Checking work during the course

Every example in this course is copied from -- or reduced from -- a program the compiler test suite runs, so the printed outputs shown in comments are real. Two habits repay attention:

1. Run `cp3 check` (or the editor CP3 diagnostics) after each small step. CP3 reports type errors *before* any code runs; fixing the first error shown usually resolves the ones after it.
2. When an example shows `console.log(...)`, the program first imports it: `import console from "std/console";`. `console` is **not** built into the language -- it is a standard-library module, like `Math`. The [Tools that are always there (built-ins) chapter](./99-global-builtins/index.md) explains which names need an import and which do not.

Readers coming from JavaScript or TypeScript may also find the [JavaScript and TypeScript guide](../for-js-developers/index.md) useful; it maps familiar ideas onto CP3 rules. Nothing in this course assumes that background: each lesson defines its terms before a term is used.

## Recap

- A **binding** is a name tied to a value; a **type** is the kind of value it may hold; **scope** is where the name can be seen.
- Learn in order: names -> functions -> choosing and repeating -> lists, text, objects and classes -> generics -> files and mistakes -> asynchronous programming. Later chapters build on these, never the other way round.
- Every chapter has its own overview page: clicking a chapter name in the sidebar opens it, and the chevron expands the lessons inside.
- CP3 rejects `any`, `void`, and `unknown` annotations on purpose -- concrete types only.
- `console.log` needs `import console from "std/console";` at the top of the file, while `Buffer` needs no import at all.

Next lesson: [Giving values names](./01-variables-and-bindings/index.md) -- creating names, and the rules for changing them.
