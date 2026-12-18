---
title: Declaring Variables with let and const
---
## What this lesson covers

This is the core lesson on creating bindings — the labelled boxes from the [chapter introduction](/language/02-variables-and-constants). The exact rules for `const` and `let` are stated, together with how to write a **type annotation** (a note that states what kind of value a name may hold) and how to declare several names in one statement.

## The words in plain language

- A **type annotation** is a short note after the name: the kind of value the binding is allowed to hold. In `let count: f64 = 0`, the annotation `: f64` says "this name holds numbers, only numbers, forever."
- **Inference** means the compiler works the kind out by itself from the first value. In `let count = 0` there is no annotation, but the compiler still *remembers* that `count` is an `i32` (a bare integer literal starts at `i32` and widens only if the value demands a wider kind). In other words: inference is the compiler filling in the note automatically — but the note still exists, and it still applies to every later assignment.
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

1. `greeting` carries an annotation (`: string`); `limit` does not. Both are fine: without an annotation, the compiler infers the kind from the initializer — `limit` is inferred as `i32` from `100`. The [Data Types chapter](/language/03-data-types/03-type-inference-and-annotations) goes deep on when to annotate and when inference is enough.
2. Neither name can ever be pointed at a different value. This line would be a **compile error** and the program would not run at all:

```ts
const port: f64 = 8080;
// port = 9000; // compile-time error: cannot reassign a const binding
```

`const` is about the *label*, not about freezing the value inside. A `const` name holding a list can still grow that list — that is mutability, in its own lesson ([Mutability](/language/02-variables-and-constants/04-mutability-and-immutability)). For now, remember: `const` = the name never changes. Give a `const` an initializer on its declaration line in normal code; that is its whole job. (The parser accepts a bare `const x;` with no initializer — it then behaves like `let x;` — but an uninitialised constant has no use, so treat the initializer as mandatory by habit.)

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
2. If a name holds two kinds of values over its life (for example, "a number, or nothing yet"), state so in the annotation: `let chosen: f64 | undefined = undefined;`. The `|` means "or". Unions get their own lesson in [Nullable and Union Types](/language/09-advanced-types/01-nullable-and-union-types).
3. Use `let` when a later line of the program must replace the value: counters, running totals, "current item" variables.

## Annotation syntax, in one place

The shape is always: keyword, name, colon, type, equals, initializer.

```ts
const enabled: bool = true;
let bytes: f64[] = [1, 2, 3];
let maybeName: string | undefined = undefined;
```

Read them out loud: "`enabled` is a `bool`, starting at `true`." The annotation is **checked against the initializer**: `const attempts: f64 = "three";` is a compile error, because text is not a number. An annotation is a promise the compiler enforces, not a comment for humans.

Annotate when:

- the initializer is absent (there is nothing to infer from);
- the value is an empty list — `const names: string[] = [];` — because an empty list reveals no element kind;
- the name holds a union such as `string | undefined`;
- the name is part of a function's public shape (parameters and results), where readers need the contract at a glance. Function signatures are taught in the [Functions chapter](/language/08-functions-and-closures).

An unannotated integer literal infers a native integer type. For example, `const port = 8080;` infers `i32`. See [Type Inference and Annotations](/language/03-data-types/03-type-inference-and-annotations) for the exact widening rule.

## Several names in one statement

CP3 accepts comma-separated declarators. Each name gets its own annotation (or none) and its own initializer, checked independently:

```ts
import console from "std/console";

let width: f64 = 40, height: f64 = 25;
const area = width * height;

console.log(`${area}`);
```

Expected output:

```text
1000
```

Here both names are annotated `f64` — a bare `25` would infer `i32`, and an `f64` variable times an `i32` variable is a compile error (`CP3411`: there are no implicit conversions), so the second declarator needs its annotation too; `area` is then inferred `f64` from `width * height`. One warning from experience: keep declarators with side effects (calls that print, timers, input) on their own lines, so the order they run is obvious to a reader. Separate single-name lines are clearer to annotate and debug; the comma form is for compact, quiet declarations like the one above.

## Declaring a name with no starting value

A `let` (or `var`) name may be declared without an initializer. What it starts at depends on the annotation, if any: an *unannotated* `let later;` starts at the special absent value `undefined` (printed literally below); a *plainly annotated* `let n: i32;` starts at `0` (and `string` at `""`, `bool` at `false`, `f64` at `0.0`) — zero-initialised, not absent; an annotated union such as `let selected: f64 | undefined;` starts absent, at `undefined`:

```ts
import console from "std/console";

let later;
console.log(later);
```

Expected output:

```text
undefined
```

This is legal, but treat it as a deliberate "not yet" state, not as a way to dodge typing: the binding still has a recorded kind. If the name will later hold a f64, annotate the whole story up front — `let selected: f64 | undefined;` — so the checker can verify every later use. (The annotated cases are covered in [Scope, Hoisting, and Initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization)).

## One name, used twice in one room

Declaring the same name twice *in the same scope* (the same block of code — scope is defined in [Scope and initialization](/language/02-variables-and-constants/05-scope-hoisting-and-initialization)) is a compile error, reported as a duplicate declaration (`CP3303`):

```ts
let value = 1;
// let value = 2; // compile-time error: duplicate declaration of 'value'
```

This protects against a classic accident: two lines contending for one label, where the second silently wins. Where a fresh name is needed, declare it in a nested block (shadowing, taught in the scope lesson) or choose a clearer second name.

## Common mistakes

- **Writing the annotation on the wrong side of the equals sign.** The annotation belongs between the name and `=`: `let count: f64 = 0`, never `let count = f64: 0`.
- **Annotating an empty list with no element kind.** `const names = [];` leaves the compiler guessing the element kind — write `const names: string[] = [];`.
- **Assuming no annotation means "any kind".** It means "inferred kind, then fixed". `let name = "John";` followed by `name = 5;` is a type mismatch error, every time.

## Recap

- `const`: label glued down; give it an initializer on its line; reassignment is a compile error.
- `let`: label movable; every assigned value must match the annotated or inferred kind.
- Annotations are enforced promises: `name: Type = value`.
- Comma-separated declarators are legal; each name is checked on its own.
- `let name;` starts at `undefined` — prefer an explicit union annotation when "not yet" is a real state.

Next lesson: [Assigning and updating](/language/02-variables-and-constants/02-reassigning-variables) — changing values, and the exact changes the compiler forbids.
