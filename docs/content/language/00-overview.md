---
title: Language overview
---
## What this lesson covers

This page maps the whole **Language** section: the subject of each chapter, the order in which the chapters are taken, and the reason for that order. No code is required to follow this page — it is the orientation lesson that precedes the lessons proper.

Think of the Language section as a staircase you climb one step at a time. Each step builds on the one below it:

1. **Language basics** — what a source file is, statements and expressions, blocks, comments, semicolons.
2. **Variables and constants** — naming values with `let` and `const`, changing them, mutability, scope, destructuring.
3. **Data types** — the everyday kinds, inference and annotations, rejected type names, fixing type errors.
4. **Numbers** — integer and floating kinds, fixed-width native types, checked arithmetic, parsing and formatting.
5. **Strings** — text as a kind, template literals, and every string operation in one place.
6. **Arrays and collections** — numbered rows, tuples, Maps, Sets, queues and stacks, typed arrays.
7. **Operators** — arithmetic, comparison, logical, bitwise, assignment, ternary, `in`, `instanceof`, `typeof`, ranges.
8. **Conditions** — `if`, `else if`, `else`, and `switch`.
9. **Loops** — `for`, `while`, `do...while`, `for...of`, `for await`, `for...in`, `break`/`continue`/labels.
10. **Functions and closures** — declarations, parameters, return values, arrow functions, closures, `this`.
11. **Objects and custom types** — object literals, shapes and interfaces, classes, inheritance, enums, copying.
12. **Advanced types** — unions, nullable types, narrowing, heterogeneous unions, aliases, literal and utility types.
13. **Generics** — code that works for any type while staying fully checked.
14. **Error handling** — throwing and catching errors, the `Error` family.
15. **Modules and imports** — splitting code into files with `import` and `export`.
16. **Async programming** — promises, `async`/`await`, timers and the event loop, timeouts, cancellation. (Threading — workers, `parallel.*`, shared resources — is a standard-library subject, taught in [Concurrency](/standard-library/25-concurrency/).)
17. **Buffers, blobs, and files** — raw bytes as built-in tools, with no import needed.
18. **Global built-ins** — every name that is always in scope with no import, and where each name is taught in depth.

## The words in plain language

Three words appear on almost every page of this course. Learn them here, once:

- **Binding** — a *name tied to a value*. The declaration `let count = 5` creates a binding called `count` that points at the value `5`. In other words, a binding is a labelled box: the label is the name, and the contents are the value.
- **Type** — the *kind* of value inside a box, and therefore the operations permitted on it. An `i32` value may be added to another compatible integer; a `string` may not. The compiler checks types **before** a program runs, so a mistake such as adding text to a number is caught during writing, not by a user.
- **Scope** — *where a name can be seen*. A name declared inside a small block of code can often only be used inside that block. In other words: scope is the room where the labelled box sits. Outside the room, the label means nothing.

## The reading order

Read the chapters in this order. Each lesson assumes only the lessons before it.

### Step 1 — Language basics

- [Language Basics](./01-language-basics/index.md) — the chapter overview: files, statements, expressions, blocks.
- [Your First CP3 Program](./01-language-basics/01-your-first-program.md) — what a `.cp3` file is and how its top-level statements run.
- [Comments](./01-language-basics/02-comments.md) — `//` line comments and `/* … */` block comments.
- [Statements, Expressions, and Blocks](./01-language-basics/03-statements-expressions-and-blocks.md) — semicolons and automatic insertion, `return` on one line, blocks as scope.

### Step 2 — Variables and constants

- [Variables and Constants](./02-variables-and-constants/index.md) — the chapter overview: bindings, choosing `let` vs `const`, and the words used for both.
- [Declaring Variables with let and const](./02-variables-and-constants/01-declaring-variables-with-let-and-const.md) — creating names with `let`/`const`, annotations, several names at once, starting with no value.
- [Reassigning Variables](./02-variables-and-constants/02-reassigning-variables.md) — changing a value with `=`, `+=`, `++`; what the compiler rejects.
- [The var Keyword and Hoisting](./02-variables-and-constants/03-the-var-keyword-and-hoisting.md) — the legacy keyword mainly for readers coming from JavaScript; new code uses `let`/`const`.
- [Mutability and Immutability](./02-variables-and-constants/04-mutability-and-immutability.md) — the difference between *replacing the value in a box* and *changing the thing the box points at*.
- [Scope, Hoisting, and Initialization](./02-variables-and-constants/05-scope-hoisting-and-initialization.md) — where names live, when they receive their first value, and what happens when a name is read too early.
- [Destructuring](./02-variables-and-constants/06-destructuring.md) — unpacking a list or an object into several names in one line.

### Step 3 — Data types

- [Data Types](./03-data-types/index.md) — the everyday kinds at a glance, with links to the chapters that own numbers, strings, lists, and shapes.
- [Booleans](./03-data-types/01-booleans.md) — `true`/`false`, `!`, and why a bare number cannot be a condition.
- [undefined and null](./03-data-types/02-undefined-and-null.md) — the two different "nothing" values, optionality, and the `??` fallback.
- [Type Inference and Annotations](./03-data-types/03-type-inference-and-annotations.md) — when the compiler works out the kind, when it must be written, and how integer literals widen.
- [Rejected Type Names: any, void, and unknown](./03-data-types/04-rejected-type-names.md) — the spellings CP3 refuses on purpose, and what to write instead.
- [Fixing Type Errors](./03-data-types/05-fixing-type-errors.md) — reading the real diagnostic codes and the fix each one asks for.

### Step 4 — Numbers and strings

- [Numbers](./04-numbers/index.md) — integer and float kinds, fixed-width native types, numeric rules, exact integers, parsing and formatting.
- [Strings](./05-strings/index.md) — text as a kind, template literals, and the complete string toolbox: searching, slicing, splitting, casing, converting.

### Step 5 — Arrays and collections

- [Arrays and Collections](./06-arrays-and-collections/index.md) — arrays and tuples, the full array toolbox, Maps and Sets, the other collections, and typed arrays.

### Step 6 — Operators, conditions, loops

- [Operators](./07-operators/index.md) — the complete operator reference, one page per family, plus the precedence table.
- [Conditions](./08-conditions/index.md) — `if`/`else if`/`else` and `switch`, with the one rule every condition obeys.
- [Loops](./09-loops/index.md) — `for`, `while`, `for...of`, `for...in`, and leaving loops early.

### Step 7 — Functions and closures

- [Functions and Closures](./10-functions-and-closures/index.md) — named functions, parameters, return values, arrow functions, closures, and `this` in methods.

### Step 8 — Objects and custom types

- [Objects and Custom Types](./11-objects-and-custom-types/index.md) — object literals, shapes and interfaces, classes with fields and methods, inheritance, enums, and copying values.

### Step 9 — Advanced types and generics

- [Advanced Types](./12-advanced-types/index.md) — unions and nullable types, narrowing, heterogeneous unions, function types and aliases, literal types, utility types.
- [Generics](./13-generics/index.md) — code that works with any type while staying fully checked: generic functions, classes, and interfaces, constraints and defaults.

### Step 10 — Errors and modules

- [Error Handling](./14-error-handling/index.md) — throwing only `Error` objects, catching them, cleaning up with `finally`.
- [Modules and Imports](./15-modules-and-imports/index.md) — sharing code across files with every import and export form.

### Step 11 — Async programming

- [Async Programming](./16-async-programming/index.md) — promises, `async`/`await`, chaining, waiting for many things, timers and the event loop, sequential-vs-concurrent patterns, timeouts, and cancellation with abort signals. Threading pointers close the chapter: the deep machinery is in the standard library's [Concurrency chapter](/standard-library/25-concurrency/).

### The side chapters

These come last because daily work rarely needs them first — open them when the need arises:

- [Buffers, Blobs, and Files](./17-buffers-and-binary-data/index.md) — raw bytes as built-in tools, with no import needed. Text (`string`) is for people, a `Buffer` is for exact bytes.
- [Global Built-ins](./18-global-built-ins/index.md) — the complete catalogue of names that are always available with no import: `Object`, `Promise`, `setTimeout`, `parseTo`, and many more, each linked to the chapter that teaches it in depth. (`parallel.*` and workers are not builtins topics — see [Concurrency](/standard-library/25-concurrency/) in the standard library.)

## One rule to carry through the whole course

CP3 syntax deliberately resembles TypeScript, and much of it is shared: readers who know TypeScript will find the lessons familiar. Three popular TypeScript spellings are nevertheless **deliberately rejected**, because CP3 refuses to present a value as checked when it is not:

- `any` — rejected (`CP3806`). There is no "anything goes" type.
- `void` — rejected as an annotation (`CP3420`). Write `undefined` for "produces no value".
- `unknown` — rejected as an annotation (`CP3421`). Write a concrete type, or `object` for an untyped value.

The [rejected type names page](./03-data-types/04-rejected-type-names.md) explains the replacement spellings, and the [fixing type errors page](./03-data-types/05-fixing-type-errors.md) teaches how to read every diagnostic the checker can produce in this area.

## Checking work during the course

Every example in this course is copied from — or reduced from — a program the compiler test suite runs, so the printed outputs shown in comments are real. Two habits repay attention:

1. Run `cp3 check` (or the editor CP3 diagnostics) after each small step. CP3 reports type errors *before* any code runs; fixing the first error shown usually resolves the ones after it.
2. When an example shows `console.log(...)`, the program first imports it: `import console from "std/console";`. `console` is **not** built into the language — it is a standard-library module, like `Math`. The [Global Built-ins chapter](./18-global-built-ins/index.md) explains which names need an import and which do not.

Readers coming from JavaScript or TypeScript may also find the [JavaScript and TypeScript guide](../for-js-developers/index.md) useful; it maps familiar ideas onto CP3 rules. Nothing in this course assumes that background: each lesson defines its terms before a term is used.

## Recap

- A **binding** is a name tied to a value; a **type** is the kind of value it may hold; **scope** is where the name can be seen.
- Learn in order: basics -> variables -> types -> numbers and strings -> arrays -> operators, conditions, loops -> functions -> objects -> advanced types and generics -> errors and modules -> async. Later chapters build on these, never the other way round.
- Every chapter has its own overview page: clicking a chapter name in the sidebar opens it, and the chevron expands the lessons inside.
- CP3 rejects `any`, `void`, and `unknown` annotations on purpose — concrete types only.
- `console.log` needs `import console from "std/console";` at the top of the file, while `Buffer` needs no import at all.

Next lesson: [Language Basics](./01-language-basics/index.md) — what a CP3 file is, and how its statements run.
