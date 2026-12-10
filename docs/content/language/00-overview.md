---
title: Language overview
---
## What this lesson covers

This page maps the whole **Language** section: the subject of each chapter, the order in which the chapters are taken, and the reason for that order. No code is required to follow this page — it is the orientation lesson that precedes the lessons proper.

Think of the Language section as a staircase. Each step builds on the one below it:

1. **Names** — how to give a value a name, change it, and know where that name can be seen.
2. **Types** — how the compiler knows what kind of value a name holds, and how it stops mistakes before a program runs.
3. **Functions** — how to package steps into reusable pieces, remember values between calls, and wait for slow work without freezing.
4. **Choosing and repeating** — how programs make decisions and loop (taught in the next chapter).
5. **Collections and objects** — lists, records, classes, and enums (the chapter after that).
6. **Generics, modules, and errors** — reusable type machinery, splitting code across files, and handling failures.

## The words in plain language

Three words appear on almost every page of this course. Learn them here, once:

- **Binding** — a *name tied to a value*. The declaration `let count = 5` creates a binding called `count` that points at the value `5`. In other words, a binding is a labelled box: the label is the name, and the contents are the value.
- **Type** — the *kind* of value inside a box, and therefore the operations permitted on it. A `number` box may be added to another number; a `string` box may not. The compiler checks types **before** a program runs, so a mistake such as adding text to a number is caught during writing, not by a user.
- **Scope** — *where a name can be seen*. A name declared inside a small block of code can often only be used inside that block. In other words: scope is the room where the labelled box sits. Outside the room, the label means nothing.

## The reading order

Read the chapters in this order. Each lesson assumes only the lessons before it.

### Step 1 — Names first

- [Bindings and declarations](./01-variables-and-bindings/01-bindings/index.md) — creating names with `let`, `const`, and the older `var`; changing a name's value; and the one strange CP3 rule about reading a name before its line.
- [Types and inference](./01-variables-and-bindings/02-types/index.md) — the kinds of values CP3 knows (`number`, `string`, `boolean`, and related kinds), when the kind must be written explicitly and when the compiler infers it.
- [Mutability](./01-variables-and-bindings/03-mutability.md) — the difference between *replacing the value in a box* and *changing the thing the box points at*. This is the most misunderstood idea in the language, so it gets its own lesson.
- [Scope and initialization](./01-variables-and-bindings/04-scope-and-initialization.md) — where names live, when they receive their first value, and what happens when a name is read too early.
- [Destructuring](./01-variables-and-bindings/05-destructuring.md) — unpacking a list or an object into several names in one line.

### Step 2 — Functions

- [Functions and closures](./02-functions/01-functions-and-closures/index.md) — named functions, arrow functions, parameters with defaults, functions that remember values between calls (**closures**, defined there in plain words), and introductory `async` functions.

### Later steps (the rest of the Language section)

- [Conditions and loops](/language/03-control-flow/01-conditions-and-loops) — choosing between paths and repeating work.
- [Arrays and objects](/language/04-values-and-objects/01-arrays-and-objects) — lists, records, classes, and interfaces, taught as *values* (this course's types chapter teaches them as *kinds* first).
- [Enums](/language/04-values-and-objects/03-enums) — a closed list of named choices.
- [Generics](/language/05-generics/01-generics) — code that works with any type while staying fully checked.
- [Modules](/language/06-modules-and-errors/01-modules) — splitting a program across files and deciding what each file shares.
- [Errors](/language/06-modules-and-errors/02-errors) — failing on purpose, catching failures, and cleaning up.

### The two side chapters

- [Native types](./07-native-types/00-overview.md) — CP3's second **numeric vocabulary**. Every package chooses one of two ways to spell numbers: the everyday `number` (a floating-point value), or fixed-width types such as `i64` and `u32` that behave like Rust/C integers. This chapter is for readers who need exact integer widths — binary file formats, protocol fields, very large counters. Everyday programs can read it last.
- [Global builtins](./99-global-builtins/index.md) — the names that are always available with no import: `Object`, `Promise`, `setTimeout`, `parseTo`, `parallel`, and many more. Think of this chapter as the index of the built-in toolbox.

## One rule to carry through the whole course

CP3 syntax deliberately resembles TypeScript, and much of it is shared: readers who know TypeScript will find the lessons familiar. Three popular TypeScript spellings are nevertheless **deliberately rejected**, because CP3 refuses to present a value as checked when it is not:

- `any` — rejected (`CP3806`). There is no "anything goes" type.
- `void` — rejected as an annotation (`CP3420`). Write `undefined` for "produces no value".
- `unknown` — rejected as an annotation (`CP3421`). Write a concrete type, or `object` for an untyped value.

The [retired type names page](./01-variables-and-bindings/02-types/04-retired-type-names.md) explains the replacement spellings, and the [resolving type errors page](./01-variables-and-bindings/02-types/05-resolving-type-errors.md) teaches how to read every diagnostic the checker can produce in this area.

## Checking work during the course

Every example in this course is copied from — or reduced from — a program the compiler test suite runs, so the printed outputs shown in comments are real. Two habits repay attention:

1. Run `cp3 check` (or the editor CP3 diagnostics) after each small step. CP3 reports type errors *before* any code runs; fixing the first error shown usually resolves the ones after it.
2. When an example shows `console.log(...)`, the program first imports it: `import console from "std/console";`. `console` is **not** built into the language — it is a standard-library module, like `Math`. The [global builtins chapter](./99-global-builtins/index.md) explains which names need an import and which do not.

Readers coming from JavaScript or TypeScript may also find the [migration guide](../for-js-developers/index.md) useful; it maps familiar ideas onto CP3 rules. Nothing in this course assumes that background: each lesson defines its terms before a term is used.

## Recap

- A **binding** is a name tied to a value; a **type** is the kind of value it may hold; **scope** is where the name can be seen.
- Learn in order: names → types → mutability → scope → destructuring → functions. Later chapters build on these, never the other way round.
- CP3 rejects `any`, `void`, and `unknown` annotations on purpose — concrete types only.
- `console.log` needs `import console from "std/console";` at the top of the file.

Next lesson: [Bindings and declarations](./01-variables-and-bindings/01-bindings/index.md) — creating names, and the rules for changing them.
