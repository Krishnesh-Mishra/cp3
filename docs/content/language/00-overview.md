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
5. **Values and objects** — strings, arrays and tuples, typed arrays, object literals, shapes and interfaces, classes, inheritance, enums, copying — the bundled everyday values, in one parent chapter with three subchapters.
6. **Operators** — arithmetic, comparison, logical, bitwise, assignment, ternary, `in`, `instanceof`, `typeof`, ranges.
7. **Control flow** — conditions (`if`/`else`, `switch`) and loops (`for`, `while`, `for...of`, `for...in`, `break`/`continue`), in one parent chapter.
8. **Functions and closures** — declarations, parameters, return values, arrow functions, closures, `this`.
9. **Advanced types** — unions, nullable types, narrowing, heterogeneous unions, aliases, literal and utility types.
10. **Generics** — code that works for any type while staying fully checked.
11. **Error handling** — throwing and catching errors, the `Error` family.
12. **Modules and imports** — splitting code into files with `import` and `export`.
13. **Async programming** — promises, `async`/`await`, timers and the event loop, patterns, and a pointer to parallel threads. (Threading — workers, `parallel.*`, shared resources — is a standard-library subject, taught in [Concurrency](/standard-library/25-concurrency/).)
14. **Buffers, blobs, and files** — raw bytes as built-in tools, with no import needed.
15. **Global built-ins** — every name that is always in scope with no import, and where each name is taught in depth.

Two placement rules keep the section honest: **collections are not language built-ins** — `Map`, `Set`, `Queue`, and friends are standard-library types you import from `"std/collections"` ([Collections](/standard-library/12-collections)) — and **threading is not async** — workers and the pool live in the standard library's [Concurrency chapter](/standard-library/25-concurrency/), while this section's Async Programming chapter teaches waiting.

## The words in plain language

Three words appear on almost every page of this course. Learn them here, once:

- **Binding** — a *name tied to a value*. The declaration `let count = 5` creates a binding called `count` that points at the value `5`. In other words, a binding is a labelled box: the label is the name, and the contents are the value.
- **Type** — the *kind* of value inside a box, and therefore the operations permitted on it. An `i32` value may be added to another compatible integer; a `string` may not. The compiler checks types **before** a program runs, so a mistake such as adding text to a number is caught during writing, not by a user.
- **Scope** — *where a name can be seen*. A name declared inside a small block of code can often only be used inside that block. In other words: scope is the room where the labelled box sits. Outside the room, the label means nothing.

## The reading order

Read the chapters in this order. Each lesson assumes only the lessons before it.

1. [Language Basics](./01-language-basics/index.md) — the chapter overview: files, statements, expressions, blocks.
   - [Your First CP3 Program](./01-language-basics/01-your-first-program.md) — what a `.cp3` file is and how its top-level statements run.
   - [Comments](./01-language-basics/02-comments.md) — `//` line comments and `/* … */` block comments.
   - [Statements, Expressions, and Blocks](./01-language-basics/03-statements-expressions-and-blocks.md) — semicolons and automatic insertion, `return` on one line, blocks as scope.
2. [Variables and Constants](./02-variables-and-constants/index.md) — the chapter overview: bindings, choosing `let` vs `const`, and the words used for both.
   - [Declaring Variables with let and const](./02-variables-and-constants/01-declaring-variables-with-let-and-const.md) — creating names, annotations, several names at once, starting with no value.
   - [Reassigning Variables](./02-variables-and-constants/02-reassigning-variables.md) — changing values with `=`, `+=`, and `++`; what the compiler rejects.
   - [The var Keyword and Hoisting](./02-variables-and-constants/03-the-var-keyword-and-hoisting.md) — the legacy keyword mainly for readers coming from JavaScript.
   - [Mutability and Immutability](./02-variables-and-constants/04-mutability-and-immutability.md) — replacing the value in a box versus changing the thing the box points at.
   - [Scope, Hoisting, and Initialization](./02-variables-and-constants/05-scope-hoisting-and-initialization.md) — where names live, when they receive their first value, and reading too early.
   - [Destructuring](./02-variables-and-constants/06-destructuring.md) — unpacking a list or an object into several names in one line.
3. [Data Types](./03-data-types/index.md) — the everyday kinds at a glance, inference and annotations, rejected type names, fixing type errors.
4. [Numbers](./04-numbers/index.md) — integer and float kinds, fixed-width native types, numeric rules, exact integers, parsing and formatting.
5. [Values and Objects](./05-values-and-objects/index.md) — the parent chapter overview, then its three subchapters:
   - [Strings](./05-values-and-objects/strings/index.md) — text as a kind, template literals, and the complete string toolbox: searching, slicing, splitting, casing, converting.
   - [Arrays](./05-values-and-objects/arrays/index.md) — arrays and tuples, the full array toolbox, and typed arrays for binary layouts.
   - [Objects and Classes](./05-values-and-objects/objects/index.md) — object literals, shapes and interfaces, classes with fields and methods, inheritance, enums, copying, and the `Object` built-in.
6. [Operators](./06-operators/index.md) — the complete operator reference, one page per family, plus the precedence table.
7. [Control Flow](./07-control-flow/index.md) — the parent chapter overview, then its two subchapters:
   - [Conditions](./07-control-flow/conditions/index.md) — `if`/`else if`/`else` and `switch`, with the one rule every condition obeys.
   - [Loops](./07-control-flow/loops/index.md) — `for`, `while`, `for...of`, `for...in`, and leaving loops early.
8. [Functions and Closures](./08-functions-and-closures/index.md) — named functions, parameters, return values, arrow functions, closures, and `this` in methods.
9. [Advanced Types](./09-advanced-types/index.md) — unions and nullable types, narrowing, heterogeneous unions, function types and aliases, literal types, utility types.
10. [Generics](./10-generics/index.md) — generic functions, classes, and interfaces; constraints and defaults.
11. [Error Handling](./11-error-handling/index.md) — throwing only `Error` objects, catching them, cleaning up with `finally`, and the `Error` family.
12. [Modules and Imports](./12-modules-and-imports/index.md) — sharing code across files with every import and export form.
13. [Async Programming](./13-async-programming/index.md) — the parent chapter overview, then its four subchapters: [Promises](./13-async-programming/promises/01-what-is-a-promise.md), [Timers](./13-async-programming/timers/01-settimeout-and-clearing-timers.md), [Async Patterns](./13-async-programming/patterns/01-sequential-and-concurrent-async-work.md), and the [Parallel Work](./13-async-programming/parallel/01-parallel-for-reduce-and-run.md) pointers.
14. [Buffers, Blobs, and Files](./14-buffers-and-binary-data/index.md) — raw bytes as built-in tools, with no import needed.
15. [Global Built-ins](./15-global-built-ins/index.md) — the complete catalogue of names that are always available with no import, each linked to the chapter that teaches it in depth.

## One rule to carry through the whole course

CP3 syntax deliberately resembles TypeScript, and much of it is shared: readers who know TypeScript will find the lessons familiar. Three popular TypeScript spellings are nevertheless **deliberately rejected**, because CP3 refuses to present a value as checked when it is not:

- `any` — rejected (`CP3806`). There is no "anything goes" type.
- `void` — rejected as an annotation (`CP3420`). Write `undefined` for "produces no value".
- `unknown` — rejected as an annotation (`CP3421`). Write a concrete type, or `object` for an untyped value.

The [rejected type names page](./03-data-types/04-rejected-type-names.md) explains the replacement spellings, and the [fixing type errors page](./03-data-types/05-fixing-type-errors.md) teaches how to read every diagnostic the checker can produce in this area.

## Checking work during the course

Every example in this course is copied from — or reduced from — a program the compiler test suite runs, so the printed outputs shown in comments are real. Two habits repay attention:

1. Run `cp3 check` (or the editor CP3 diagnostics) after each small step. CP3 reports type errors *before* any code runs; fixing the first error shown usually resolves the ones after it.
2. When an example shows `console.log(...)`, the program first imports it: `import console from "std/console";`. `console` is **not** built into the language — it is a standard-library module, like `Math`. The [Global Built-ins chapter](./15-global-built-ins/index.md) explains which names need an import and which do not.

Readers coming from JavaScript or TypeScript may also find the [JavaScript and TypeScript guide](../for-js-developers/index.md) useful; it maps familiar ideas onto CP3 rules. Nothing in this course assumes that background: each lesson defines its terms before a term is used.

## Recap

- A **binding** is a name tied to a value; a **type** is the kind of value it may hold; **scope** is where the name can be seen.
- Learn in order: basics -> variables -> types -> numbers -> values and objects -> operators -> control flow -> functions -> advanced types and generics -> errors and modules -> async. Later chapters build on these, never the other way round.
- Collections (`Map`, `Set`, queues, caches) are standard-library imports, not language built-ins; threading lives in the standard library's Concurrency chapter, not in async.
- Every chapter has its own overview page: clicking a chapter name in the sidebar opens it, and the chevron expands the subchapters inside.
- CP3 rejects `any`, `void`, and `unknown` annotations on purpose — concrete types only.

Next lesson: [Language Basics](./01-language-basics/index.md) — what a CP3 file is, and how its statements run.
