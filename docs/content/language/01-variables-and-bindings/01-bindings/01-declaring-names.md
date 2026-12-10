---
title: "Declaring names with let and const"
---
## What this lesson covers

This is the core lesson on creating bindings — the labelled boxes from the [chapter introduction](./index.md). The exact rules for `const` and `let` are stated, together with how to write a **type annotation** (a note that states what kind of value a name may hold) and how to declare several names in one statement.

## The words in plain language

- A **type annotation** is a short note after the name: the kind of value the binding is allowed to hold. In `let count: number = 0`, the annotation `: number` says "this name holds numbers, only numbers, forever."
- **Inference** means the compiler works the kind out by itself from the first value. In `let count = 0` there is no annotation, but the compiler still *remembers* that `count` is a `number`. In other words: inference is the compiler filling in the note automatically — but the note still exists, and it still applies to every later assignment.
- A **declarator** is one name-plus-initializer inside a declaration statement. A statement can carry several declarators separated by commas, like `let a = 1, b = 2;` — each name is its own box with its own note.

## `const`: the label that never moves

```ts
import console from "std/console";

const greeting: string = "Hello";
const limit = 100;

console.log(greeting);
console.log(`${limit}`);
```

Expected output:

```text
Hello
100
```

Two things to notice:

1. `greeting` carries an annotation (`: string`); `limit` does not. Both are fine: without an annotation, the compiler infers the kind from the initializer — `limit` is a `number` because `100` is a number. The [Types chapter](../02-types/02-inference-and-unions/01-inference-and-annotation.md) goes deep on when to annotate and when inference is enough.
2. Neither name can ever be pointed at a different value. This line would be a **compile error** and the program would not run at all:

```ts
const port: number = 8080;
// port = 9000; // compile-time error: cannot reassign a const binding
```

`const` is about the *label*, not about freezing the value inside. A `const` name holding a list can still grow that list — that is mutability, in its own lesson ([Mutability](../03-mutability.md)). For now, remember: `const` = the name never changes. Always give a `const` an initializer on its declaration line; that is its whole job.

## `let`: the label that may be moved

```ts
import console from "std/console";

let count = 0;
count = count + 1;
count = count + 1;

let title = "Draft";
title = "Published";

console.log(`${count}`);
console.log(title);
```

Expected output:

```text
2
Published
```

Rules, stated plainly:

1. A `let` binding may be reassigned any number of times — **but** every new value must be the same kind the compiler recorded at declaration. `title` was inferred as `string`, so only strings may ever be assigned to it. `title = 42;` is a type mismatch error, caught before the program runs.
2. If a name holds two kinds of values over its life (for example, "a number, or nothing yet"), state so in the annotation: `let chosen: number | undefined = undefined;`. The `|` means "or". Unions get their own lesson in the [Types chapter](../02-types/02-inference-and-unions/02-nullable-and-union-types.md).
3. Use `let` when a later line of the program must replace the value: counters, running totals, "current item" variables.

## Annotation syntax, in one place

The shape is always: keyword, name, colon, type, equals, initializer.

```ts
const enabled: boolean = true;
let bytes: number[] = [1, 2, 3];
let maybeName: string | undefined = undefined;
```

Read them out loud: "`enabled` is a `boolean`, starting at `true`." The annotation is **checked against the initializer**: `const attempts: number = "three";` is a compile error, because text is not a number. An annotation is a promise the compiler enforces, not a comment for humans.

Annotate when:

- the initializer is absent (there is nothing to infer from);
- the value is an empty list — `const names: string[] = [];` — because an empty list reveals no element kind;
- the name holds a union such as `string | undefined`;
- the name is part of a function's public shape (parameters and results), where readers need the contract at a glance. Function signatures are taught in the [Functions chapter](../../02-functions/01-functions-and-closures/index.md).

Under a `"native"` type mode (explained in [Native types](../../07-native-types/00-overview.md)), an un-annotated integer literal infers a fixed-width integer type instead of `number` — for example `const port = 8080;` is a 32-bit integer there, not a floating-point `number`. The exact widening rule is taught in [Inference and annotation](../02-types/02-inference-and-unions/01-inference-and-annotation.md).

## Several names in one statement

CP3 accepts comma-separated declarators. Each name gets its own annotation (or none) and its own initializer, checked independently:

```ts
import console from "std/console";

let width: number = 40, height = 25;
const area = width * height;

console.log(`${area}`);
```

Expected output:

```text
1000
```

Here `width` is annotated `number` and `height` is inferred `number`; `area` is inferred from `width * height`. One warning from experience: keep declarators with side effects (calls that print, timers, input) on their own lines, so the order they run is obvious to a reader. Separate single-name lines are clearer to annotate and debug; the comma form is for compact, quiet declarations like the one above.

## Declaring a name with no starting value

A `let` (or `var`) name may be declared without an initializer. CP3 starts it at the special absent value `undefined`, and the printed output is literally the word `undefined`:

```ts
import console from "std/console";

let later;
console.log(later);
```

Expected output:

```text
undefined
```

This is legal, but treat it as a deliberate "not yet" state, not as a way to dodge typing: the binding still has a recorded kind. If the name will later hold a number, annotate the whole story up front — `let selected: number | undefined;` — so the checker can verify every later use. (Names declared without initializers inside functions still get the `undefined` start; see [Scope and initialization](../04-scope-and-initialization.md).)

## One name, used twice in one room

Declaring the same name twice *in the same scope* (the same block of code — scope is defined in [Scope and initialization](../04-scope-and-initialization.md)) is a compile error, reported as a duplicate declaration (`CP3303`):

```ts
let value = 1;
// let value = 2; // compile-time error: duplicate declaration of 'value'
```

This protects against a classic accident: two lines contending for one label, where the second silently wins. Where a fresh name is needed, declare it in a nested block (shadowing, taught in the scope lesson) or choose a clearer second name.

## Common mistakes

- **Writing the annotation on the wrong side of the equals sign.** The annotation belongs between the name and `=`: `let count: number = 0`, never `let count = number: 0`.
- **Annotating an empty list with no element kind.** `const names = [];` leaves the compiler guessing the element kind — write `const names: string[] = [];`.
- **Assuming no annotation means "any kind".** It means "inferred kind, then fixed". `let name = "John";` followed by `name = 5;` is a type mismatch error, every time.

## Recap

- `const`: label glued down; always initialized; reassignment is a compile error.
- `let`: label movable; every assigned value must match the annotated or inferred kind.
- Annotations are enforced promises: `name: Type = value`.
- Comma-separated declarators are legal; each name is checked on its own.
- `let name;` starts at `undefined` — prefer an explicit union annotation when "not yet" is a real state.

Next lesson: [Assigning and updating](./02-assigning-and-updating.md) — changing values, and the exact changes the compiler forbids.
